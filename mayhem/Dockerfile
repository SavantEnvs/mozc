# syntax=docker/dockerfile:1.7
# Commit image for mozc (Google Japanese Input engine), built with Bazel on the org base.
FROM ghcr.io/savantenvs/base:20261023

ARG COMMIT
ARG REPO_URL
ARG SOURCE_DATE_EPOCH
ARG SANITIZER_FLAGS
ARG COVERAGE_FLAGS=
ARG MAYHEM_JOBS=

# Bazel 9.0.2 (the version upstream pins in src/.bazeliskrc), pinned by sha256. Its repository
# cache and output root live under /opt/toolchains/bazel ($HOME-independent), owned by mayhem so
# the first (online) build fills them and the offline PATCH re-run reads them.
USER root
ARG BAZEL_VERSION=9.0.2
ARG BAZEL_SHA256=422e7a1690b76d7e615c29091d3aca28d0bd3a93fe3c93cbefb8f72d774926d5
RUN mkdir -p /opt/toolchains/bazel/bin \
 && curl -fsSL -o /opt/toolchains/bazel/bin/bazel \
      https://github.com/bazelbuild/bazel/releases/download/${BAZEL_VERSION}/bazel-${BAZEL_VERSION}-linux-x86_64 \
 && echo "${BAZEL_SHA256}  /opt/toolchains/bazel/bin/bazel" | sha256sum -c - \
 && chmod 755 /opt/toolchains/bazel/bin/bazel \
 && mkdir -p /opt/toolchains/bazel/root /opt/toolchains/bazel/repo-cache \
 && chown 2000:2000 /opt/toolchains/bazel/root /opt/toolchains/bazel/repo-cache /opt/toolchains/bazel
ENV PATH=/opt/toolchains/bazel/bin:$PATH

USER mayhem
WORKDIR /mayhem
COPY --chown=2000:2000 . /mayhem

RUN bash mayhem/build.sh

RUN if [ -f mayhem/test.sh ]; then bash mayhem/test.sh; else echo "no mayhem/test.sh"; fi

LABEL org.opencontainers.image.source="${REPO_URL}" \
      org.opencontainers.image.revision="${COMMIT}" \
      rlenv.tier="commit" \
      rlenv.source_date_epoch="${SOURCE_DATE_EPOCH}" \
      rlenv.user="mayhem"

USER mayhem
WORKDIR /mayhem
