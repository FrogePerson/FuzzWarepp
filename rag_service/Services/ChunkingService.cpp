#include "ChunkingService.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>

namespace {

    std::string trim(const std::string& s) {
        size_t start = 0;
        while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) {
            ++start;
        }
        size_t end = s.size();
        while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) {
            --end;
        }
        return s.substr(start, end - start);
    }

    std::vector<std::string> splitNormalizedLines(const std::string& raw) {
        std::vector<std::string> lines;
        std::string current;
        current.reserve(256);

        int consecutiveBlank = 0;
        for (size_t i = 0; i < raw.size(); ++i) {
            char c = raw[i];
            if (c == '\r') {
                continue;
            }
            if (c == '\n') {
                if (trim(current).empty()) {
                    ++consecutiveBlank;
                    if (consecutiveBlank <= 1) {
                        lines.push_back("");
                    }
                }
                else {
                    consecutiveBlank = 0;
                    lines.push_back(current);
                }
                current.clear();
            }
            else {
                current.push_back(c);
            }
        }
        if (!trim(current).empty()) {
            lines.push_back(current);
        }
        return lines;
    }

    bool parseMarkdownHeader(const std::string& line, int& outLevel, std::string& outTitle) {
        size_t pos = 0;
        while (pos < line.size() && line[pos] == ' ') {
            ++pos;
        }

        int hashes = 0;
        while (pos < line.size() && line[pos] == '#' && hashes < 6) {
            ++hashes;
            ++pos;
        }

        if (hashes == 0 || pos >= line.size() || line[pos] != ' ') {
            return false;
        }

        std::string title = trim(line.substr(pos + 1));
        while (!title.empty() && title.back() == '#') {
            title.pop_back();
        }
        title = trim(title);
        if (title.empty()) {
            return false;
        }

        outLevel = hashes;
        outTitle = title;
        return true;
    }

    bool isTableRow(const std::string& trimmedLine) {
        if (trimmedLine.size() < 3 || trimmedLine.front() != '|') {
            return false;
        }
        return trimmedLine.find('|', 1) != std::string::npos;
    }

    bool isTableSeparator(const std::string& trimmedLine) {
        if (!isTableRow(trimmedLine)) {
            return false;
        }
        bool hasDash = false;
        for (unsigned char ch : trimmedLine) {
            if (ch == '-') {
                hasDash = true;
            }
            else if (ch != '|' && ch != ':' && ch != ' ' && ch != '\t') {
                return false;
            }
        }
        return hasDash;
    }

    std::string buildSectionPath(const std::array<std::string, 7>& stack) {
        std::string path;
        for (int lvl = 1; lvl <= 6; ++lvl) {
            if (!stack[lvl].empty()) {
                if (!path.empty()) {
                    path += " > ";
                }
                path += stack[lvl];
            }
        }
        return path;
    }

    std::string extractUtf8SafeTail(const std::string& text, size_t maxBytes) {
        if (text.empty() || maxBytes == 0) {
            return "";
        }
        if (text.size() <= maxBytes) {
            return trim(text);
        }

        size_t pos = text.size() - maxBytes;

        while (pos < text.size() && (static_cast<unsigned char>(text[pos]) & 0xC0) == 0x80) {
            ++pos;
        }

        size_t wsPos = pos;
        while (wsPos < text.size() && !std::isspace(static_cast<unsigned char>(text[wsPos]))) {
            ++wsPos;
        }
        if (wsPos < text.size()) {
            pos = wsPos + 1;
        }

        return trim(text.substr(pos));
    }

}

std::vector<RagChunk> ChunkingService::splitMarkdown(
    const std::string& rawMarkdown,
    const ChunkingConfig& cfg)
{
    const auto lines = splitNormalizedLines(rawMarkdown);

    std::vector<RagChunk> chunks;
    std::array<std::string, 7> headerStack{};
    std::string sectionPath;

    std::string buffer;
    bool hasBodyContent = false;
    bool inTable = false;
    std::string tableHeader;

    auto flushBuffer = [&]() {
        std::string cleaned = trim(buffer);
        if (!cleaned.empty()) {
            RagChunk chunk;
            chunk.sectionPath = sectionPath;
            chunk.chunkIndex = static_cast<int>(chunks.size());
            chunk.content = std::move(cleaned);
            chunks.push_back(std::move(chunk));
        }
        buffer.clear();
        hasBodyContent = false;
        };

    for (size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const std::string trimmed = trim(line);

        // 1. Markdown Header (# .. ######)
        int headerLevel = 0;
        std::string headerTitle;
        if (parseMarkdownHeader(line, headerLevel, headerTitle)) {
            if (hasBodyContent) {
                flushBuffer();
            }
            inTable = false;
            tableHeader.clear();

            headerStack[headerLevel] = headerTitle;
            for (int lvl = headerLevel + 1; lvl <= 6; ++lvl) {
                headerStack[lvl].clear();
            }
            sectionPath = buildSectionPath(headerStack);

            if (!buffer.empty()) {
                buffer += "\n";
            }
            buffer += line;
            continue;
        }

        // 2. Markdown Table
        if (isTableRow(trimmed)) {
            if (!inTable) {
                // Check if next line is the "|---|---|" separator
                bool hasSep = (i + 1 < lines.size()) && isTableSeparator(trim(lines[i + 1]));
                std::string candidateHeader = hasSep
                    ? (line + "\n" + lines[i + 1])
                    : line;

                // Start the table in a fresh chunk if current buffer is already nearly full
                if (hasBodyContent && buffer.size() + candidateHeader.size() + 250 > cfg.maxChunkChars) {
                    flushBuffer();
                }

                inTable = true;
                tableHeader = candidateHeader;

                if (!buffer.empty()) {
                    buffer += "\n";
                }
                buffer += candidateHeader;
                hasBodyContent = true;

                if (hasSep) {
                    ++i;  // Consume separator line
                }
                continue;
            }

            // Already inside a table: split strictly on row boundary and repeat header
            if (hasBodyContent &&
                buffer.size() + line.size() + 1 > cfg.maxChunkChars &&
                buffer.size() > tableHeader.size()) {
                flushBuffer();
                buffer = tableHeader + "\n" + line;
                hasBodyContent = true;
            }
            else {
                buffer += "\n" + line;
                hasBodyContent = true;
            }
            continue;
        }

        // 3. Plain text / blank line
        if (inTable && !trimmed.empty()) {
            inTable = false;
            tableHeader.clear();
        }
        else if (inTable && trimmed.empty()) {
            inTable = false;
            tableHeader.clear();
        }

        if (trimmed.empty()) {
            if (!buffer.empty() && buffer.back() != '\n') {
                buffer += "\n";
            }
            continue;
        }

        if (hasBodyContent && buffer.size() + line.size() + 1 > cfg.maxChunkChars) {
            std::string overlapTail = extractUtf8SafeTail(buffer, cfg.overlapChars);
            flushBuffer();
            if (!overlapTail.empty()) {
                buffer = overlapTail + "\n" + line;
            }
            else {
                buffer = line;
            }
            hasBodyContent = true;
        }
        else {
            if (!buffer.empty()) {
                buffer += "\n";
            }
            buffer += line;
            hasBodyContent = true;
        }
    }

    if (!trim(buffer).empty()) {
        flushBuffer();
    }

    return chunks;
}

std::string ChunkingService::buildEmbeddingInput(
    const std::string& componentId,
    const RagChunk& chunk)
{
    std::ostringstream oss;
    if (!componentId.empty()) {
        oss << "Component: " << componentId << "\n";
    }
    if (!chunk.sectionPath.empty()) {
        oss << "Section: " << chunk.sectionPath << "\n";
    }
    oss << "Content:\n" << chunk.content;
    return oss.str();
}