FROM drogonframework/drogon:latest AS builder

WORKDIR /src
COPY CMakeLists.txt main.cpp ./
COPY Controllers ./Controllers
COPY Services ./Services
COPY Repository ./Repository

RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build build -j$(nproc)

FROM drogonframework/drogon:latest AS runtime

RUN apt-get update && \
    apt-get install -y --no-install-recommends poppler-utils && \
    rm -rf /var/lib/apt/lists/*

WORKDIR /app
COPY --from=builder /src/build/rag_service ./rag_service
RUN mkdir -p /app/storage

ENV RAG_PORT=8081
ENV STORAGE_DIR=/app/storage

EXPOSE 8081

CMD ["./rag_service"]