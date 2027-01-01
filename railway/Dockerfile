# Servatrice for Railway: the Commander server, set up from environment variables.
# Build context is the repository root (Railway's Dockerfile path: railway/Dockerfile).

# -------- Build Stage --------
FROM ubuntu:26.04 AS build

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
      build-essential \
      cmake \
      ninja-build \
      file \
      g++ \
      git \
      libmariadb-dev-compat \
      libprotobuf-dev \
      libqt6sql6-mysql \
      libssl-dev \
      qt6-websockets-dev \
      protobuf-compiler \
      qt6-tools-dev \
      qt6-tools-dev-tools

WORKDIR /src
COPY . .
RUN cmake \
      -S . \
      -B build \
      -G Ninja \
      -DWITH_CLIENT=0 \
      -DWITH_ORACLE=0 \
      -DWITH_SERVER=1 \
    && cmake --build build \
    && cmake --install build


# -------- Runtime Stage --------
FROM ubuntu:26.04

ARG DEBIAN_FRONTEND=noninteractive

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
      ca-certificates \
      libprotobuf32t64 \
      libqt6sql6-mysql \
      libqt6websockets6 \
      libssl3 \
      mariadb-client \
      python3 \
    && apt-get clean \
    && rm -rf /var/lib/apt/lists/*

COPY --from=build /usr/local /usr/local
COPY servatrice/servatrice.sql /opt/servatrice/servatrice.sql
COPY servatrice/migrations /opt/servatrice/migrations
COPY railway/entrypoint.sh /opt/servatrice/entrypoint.sh
COPY railway/ai_agents.py /opt/servatrice/ai_agents.py
RUN chmod 755 /opt/servatrice/entrypoint.sh

WORKDIR /home/servatrice

EXPOSE 4747
ENTRYPOINT [ "/opt/servatrice/entrypoint.sh" ]
