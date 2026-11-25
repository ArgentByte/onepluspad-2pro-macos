# SPDX-License-Identifier: BSD-2-Clause-Patent
ARG BASE=ubuntu:24.04
FROM ${BASE}
COPY debs/ /tmp/debs/
RUN apt-get -qq -y --no-install-recommends install /tmp/debs/*.deb && rm -rf /tmp/debs
COPY archives/ /tmp/archives/
RUN set -eu; cd /tmp/archives; for archive in *.tar.xz; do tar -xf "$archive"; done; \
    for component in rustc-*linux-gnu rust-std-*linux-gnu rust-src-*; do \
      if [ -d "$component" ]; then "$component/install.sh" --prefix=/opt/rust --disable-ldconfig; fi; \
    done; \
    install -m755 bindgen-cli-x86_64-unknown-linux-gnu/bindgen /opt/rust/bin; rm -rf /tmp/archives
ENV PATH="/opt/rust/bin:${PATH}" RUSTC=rustc BINDGEN=bindgen RUSTC_BOOTSTRAP=1 \
    RUST_LIB_SRC=/opt/rust/lib/rustlib/src/rust/library LIBCLANG_PATH=/usr/lib/llvm-18/lib
