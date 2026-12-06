FROM drogonframework/drogon:latest AS builder

WORKDIR /src
COPY CMakeLists.txt main.cpp ./
COPY Controllers ./Controllers
COPY Services ./Services
COPY Repository ./Repository
COPY www ./www

RUN cmake -B build -DCMAKE_BUILD_TYPE=Release && \
    cmake --build build -j$(nproc)

RUN apt-get update && \
    apt-get install -y --no-install-recommends ca-certificates poppler-utils && \
    rm -rf /var/lib/apt/lists/*

FROM drogonframework/drogon:latest AS runtime

WORKDIR /app
COPY --from=builder /src/build/orchestrator ./orchestrator
COPY --from=builder /src/www ./www
RUN mkdir -p /app/storage

ENV ORCHESTRATOR_PORT=8080
ENV STATIC_ROOT=/app/www
ENV STORAGE_DIR=/app/storage
ENV RAG_SERVICE_URL=http://rag-service:8081

EXPOSE 8080

CMD ["./orchestrator"]