FROM gcc:13-bookworm AS builder

WORKDIR /app

COPY Makefile ./
COPY include/ ./include/
COPY lib/ ./lib/
RUN make libcommon

COPY apps/loadgen ./apps/loadgen/
RUN make loadgen

FROM debian:bookworm-slim

RUN useradd -m -u 1000 genuser

WORKDIR /app

COPY --from=builder /app/apps/loadgen/loadgen ./loadgen

USER genuser

CMD ["./loadgen"]
