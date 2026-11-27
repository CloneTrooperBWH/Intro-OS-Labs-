FROM gcc:13-bookworm AS builder

WORKDIR /app

COPY Makefile ./
COPY include/ ./include/
COPY lib/ ./lib/
RUN make libcommon

COPY apps/backend ./apps/backend/
RUN make backend

FROM debian:bookworm-slim

RUN useradd -m -u 1000 genuser

WORKDIR /app
COPY --from=builder /app/apps/backend/backend ./backend

USER genuser

CMD ["./backend"]
