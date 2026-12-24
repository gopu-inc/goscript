# syntax=docker/dockerfile:1

ARG GOSCRIPT_VERSION=dev

FROM debian:bookworm-slim AS builder

ARG GOSCRIPT_VERSION
LABEL org.opencontainers.image.title="Goscript" \
      org.opencontainers.image.description="Goscript scripting runtime and Golem package manager" \
      org.opencontainers.image.version="${GOSCRIPT_VERSION}"

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
        build-essential bison ca-certificates flex libffi-dev libreadline-dev zlib1g-dev \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /usr/src/goscript
COPY . .

# Build the command-line runtime without the optional Qt desktop backend.
RUN make gd \
    && mkdir -p /opt/rootfs/usr/local/bin \
               /opt/rootfs/usr/local/lib/goscript \
               /opt/rootfs/usr/local/share/goscript \
    && install -m 0755 build/bin/gd /opt/rootfs/usr/local/bin/gd \
    && install -m 0755 lib/golem/golem-launcher.sh /opt/rootfs/usr/local/bin/golem \
    && cp -R lib/. /opt/rootfs/usr/local/share/goscript/ \
    && cp -R lib/. /opt/rootfs/usr/local/lib/goscript/ \
    && install -m 0644 LICENSE /opt/rootfs/usr/local/share/goscript/LICENSE

FROM debian:bookworm-slim

ARG GOSCRIPT_VERSION=dev
LABEL org.opencontainers.image.title="Goscript" \
      org.opencontainers.image.description="Goscript scripting runtime and Golem package manager" \
      org.opencontainers.image.version="${GOSCRIPT_VERSION}" \
      org.opencontainers.image.source="https://github.com/gopu-inc/goscript"

RUN apt-get update \
    && apt-get install -y --no-install-recommends libffi8 libreadline8 zlib1g \
    && rm -rf /var/lib/apt/lists/* \
    && useradd --create-home --uid 1000 goscript

COPY --from=builder /opt/rootfs/ /

ENV GOSCRIPT_PREFIX=/usr/local \
    GOSCRIPT_SHARE_DIR=/usr/local/share/goscript \
    PATH=/usr/local/bin:$PATH

WORKDIR /workspace
USER goscript

ENTRYPOINT ["gd"]
CMD ["--help"]
