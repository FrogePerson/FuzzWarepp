import os
from pathlib import Path
from typing import List, Optional

import fitz
import pymupdf4llm
from docx import Document
from docx.oxml.table import CT_Tbl
from docx.oxml.text.paragraph import CT_P
from docx.table import Table
from docx.text.paragraph import Paragraph
from fastapi import FastAPI, HTTPException
from pydantic import BaseModel, Field

STORAGE_DIR = Path(os.getenv("STORAGE_DIR", "/app/storage")).resolve()

app = FastAPI(title="FuzzWare++ doc-converter", version="1.0.0")

import re

class TocRequest(BaseModel):
    file_path: str


class PageRange(BaseModel):
    start_page: int = Field(..., ge=1)
    end_page: int = Field(..., ge=1)


class ConvertRequest(BaseModel):
    file_path: str
    ranges: List[PageRange] = Field(default_factory=list)
    save_markdown: bool = False


class ChapterItem(BaseModel):
    id: int
    level: int
    title: str
    start_page: int
    end_page: int


def clean_datasheet_markdown(md: str) -> str:
    out = []
    for line in md.splitlines():
        s = line.strip()

        if re.fullmatch(r"-{3,}", s):
            continue

        m_hdr = re.match(r"^(#{1,6})\s+(.+)$", s)
        if m_hdr:
            text = m_hdr.group(2).strip()
            if text and (text[0].islower() or len(text) > 120 or text.endswith(".")):
                out.append(text)
                continue

        if not s.startswith("#") and not s.startswith("|"):
            plain = s.replace("**", "").strip()
            m_sec = re.match(r"^(\d+(?:\.\d+)+)\s+([A-ZÀ-ß¨].+)$", plain)
            if m_sec and len(plain) <= 120 and not plain.endswith((".", ";", ":")):
                depth = min(2 + m_sec.group(1).count("."), 4)
                out.append(f"{'#' * depth} {m_sec.group(1)} {m_sec.group(2).strip()}")
                continue

        out.append(line)

    return "\n".join(out)


def resolve_safe_path(raw_path: str) -> Path:
    path = Path(raw_path).resolve()
    if not path.is_relative_to(STORAGE_DIR):
        raise HTTPException(status_code=400, detail="File path is outside STORAGE_DIR")
    if not path.exists() or not path.is_file():
        raise HTTPException(status_code=404, detail=f"File not found: {raw_path}")
    return path


def extract_pdf_toc(path: Path) -> dict:
    with fitz.open(str(path)) as doc:
        page_count = doc.page_count
        raw_toc = doc.get_toc(simple=True)  # [[level, title, page], ...]

        if not raw_toc:
            return {
                "ok": True,
                "format": "pdf",
                "page_count": page_count,
                "has_toc": False,
                "chapters": [
                    {
                        "id": 1,
                        "level": 1,
                        "title": "Full document (no embedded bookmarks)",
                        "start_page": 1,
                        "end_page": max(1, page_count),
                    }
                ],
            }

        chapters: List[dict] = []
        total = len(raw_toc)

        for idx, (level, title, page) in enumerate(raw_toc):
            start_page = max(1, min(int(page), page_count))
            end_page = page_count

            for next_idx in range(idx + 1, total):
                next_level, _, next_page = raw_toc[next_idx]
                if next_level <= level:
                    candidate = max(1, min(int(next_page), page_count))
                    end_page = max(start_page, candidate - 1) if candidate > start_page else start_page
                    break

            chapters.append(
                {
                    "id": idx + 1,
                    "level": int(level),
                    "title": str(title).strip() or f"Section {idx + 1}",
                    "start_page": start_page,
                    "end_page": end_page,
                }
            )

        return {
            "ok": True,
            "format": "pdf",
            "page_count": page_count,
            "has_toc": True,
            "chapters": chapters,
        }


def iter_docx_blocks(doc: Document):
    body = doc.element.body
    for child in body.iterchildren():
        if isinstance(child, CT_P):
            yield Paragraph(child, doc)
        elif isinstance(child, CT_Tbl):
            yield Table(child, doc)


def docx_table_to_markdown(table: Table) -> str:
    rows = []
    for row in table.rows:
        cells = [cell.text.replace("\n", " ").replace("|", "\\|").strip() for cell in row.cells]
        rows.append(cells)

    if not rows:
        return ""

    col_count = max(len(r) for r in rows)
    normalized = [r + [""] * (col_count - len(r)) for r in rows]

    lines = [
        "| " + " | ".join(normalized[0]) + " |",
        "| " + " | ".join(["---"] * col_count) + " |",
    ]
    for r in normalized[1:]:
        lines.append("| " + " | ".join(r) + " |")
    return "\n".join(lines)


def split_docx_sections(path: Path) -> List[dict]:
    doc = Document(str(path))
    sections: List[dict] = []
    current = {"level": 1, "title": "Introduction", "blocks": []}

    for block in iter_docx_blocks(doc):
        if isinstance(block, Paragraph):
            text = block.text.strip()
            if not text:
                continue
            style_name = (block.style.name or "").lower()
            if style_name.startswith("heading"):
                if current["blocks"]:
                    sections.append(current)
                parts = style_name.split()
                level = int(parts[1]) if len(parts) > 1 and parts[1].isdigit() else 1
                level = max(1, min(level, 6))
                current = {
                    "level": level,
                    "title": text,
                    "blocks": [f"{'#' * level} {text}"],
                }
            else:
                current["blocks"].append(text)
        elif isinstance(block, Table):
            md_table = docx_table_to_markdown(block)
            if md_table:
                current["blocks"].append(md_table)

    if current["blocks"]:
        sections.append(current)

    if not sections:
        sections.append({"level": 1, "title": "Empty document", "blocks": []})

    return sections


def extract_docx_toc(path: Path) -> dict:
    sections = split_docx_sections(path)
    chapters = [
        {
            "id": idx + 1,
            "level": sec["level"],
            "title": sec["title"],
            "start_page": idx + 1,
            "end_page": idx + 1,
        }
        for idx, sec in enumerate(sections)
    ]
    return {
        "ok": True,
        "format": "docx",
        "page_count": len(sections),
        "has_toc": len(sections) > 1,
        "chapters": chapters,
    }


@app.get("/health")
def health():
    return {"ok": True}


@app.post("/api/toc")
def get_toc(req: TocRequest):
    path = resolve_safe_path(req.file_path)
    ext = path.suffix.lower()

    if ext == ".pdf":
        return extract_pdf_toc(path)
    if ext == ".docx":
        return extract_docx_toc(path)

    raise HTTPException(status_code=415, detail=f"Unsupported file extension: {ext}")


@app.post("/api/to-markdown")
def convert_to_markdown(req: ConvertRequest):
    path = resolve_safe_path(req.file_path)
    ext = path.suffix.lower()

    if ext == ".pdf":
        with fitz.open(str(path)) as doc:
            page_count = doc.page_count
            if req.ranges:
                page_set = set()
                for r in req.ranges:
                    start = max(1, min(r.start_page, page_count))
                    end = max(start, min(r.end_page, page_count))
                    for p in range(start, end + 1):
                        page_set.add(p - 1)  # 0-based for PyMuPDF4LLM
                selected_pages = sorted(page_set)
            else:
                selected_pages = list(range(page_count))

            if not selected_pages:
                raise HTTPException(status_code=400, detail="No valid pages selected")

            markdown = pymupdf4llm.to_markdown(doc, pages=selected_pages, table_strategy="lines_strict")
            pages_processed = len(selected_pages)

    elif ext == ".docx":
        sections = split_docx_sections(path)
        total = len(sections)
        if req.ranges:
            sec_set = set()
            for r in req.ranges:
                start = max(1, min(r.start_page, total))
                end = max(start, min(r.end_page, total))
                for s in range(start, end + 1):
                    sec_set.add(s - 1)
            selected_indices = sorted(sec_set)
        else:
            selected_indices = list(range(total))

        if not selected_indices:
            raise HTTPException(status_code=400, detail="No valid sections selected")

        markdown = "\n\n".join(
            "\n\n".join(sections[i]["blocks"]) for i in selected_indices
        )
        pages_processed = len(selected_indices)
    else:
        raise HTTPException(status_code=415, detail=f"Unsupported file extension: {ext}")

    markdown = clean_datasheet_markdown(markdown)

    md_path: Optional[str] = None
    if req.save_markdown:
        out_file = path.with_suffix(".md")
        out_file.write_text(markdown, encoding="utf-8")
        md_path = str(out_file)
    
    return {
        "ok": True,
        "file_path": str(path),
        "markdown_path": md_path,
        "pages_processed": pages_processed,
        "chars_count": len(markdown),
        "markdown": markdown,
    }