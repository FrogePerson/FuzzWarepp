FROM python:3.12-slim

WORKDIR /app

COPY requirements.txt .
RUN pip install --no-cache-dir -r requirements.txt

COPY app.py .

ENV DOC_CONVERTER_PORT=8082
ENV STORAGE_DIR=/app/storage

EXPOSE 8082

CMD ["sh", "-c", "uvicorn app:app --host 0.0.0.0 --port ${DOC_CONVERTER_PORT}"]