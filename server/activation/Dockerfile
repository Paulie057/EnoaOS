# SPDX-License-Identifier: LicenseRef-EnoaSoft-Source-Available
# Copyright (c) 2026 EnoaSoft. All rights reserved.
FROM python:3.12-slim
RUN pip install --no-cache-dir cryptography==43.0.3 && useradd -r -u 10001 enoa && mkdir /data && chown enoa /data
COPY enoa_activation_server.py /app/
USER enoa
VOLUME ["/data", "/keys"]
EXPOSE 8080
ENTRYPOINT ["python3", "/app/enoa_activation_server.py", "--db", "/data/activations.db"]
CMD ["serve", "--key", "/keys/private.pem", "--listen", "0.0.0.0:8080"]
