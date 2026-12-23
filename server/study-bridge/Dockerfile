FROM python:3.13-slim

# anki liefert fertige Wheels; fonttools, freetype-py und pillow braucht der
# Deck-Bau, python-multipart die Formulare.
RUN pip install --no-cache-dir \
      anki==26.8.1 fastapi==0.115.6 "uvicorn[standard]==0.32.1" \
      cryptography==44.0.0 python-multipart==0.0.20 \
      fonttools==4.56.0 freetype-py==2.5.1 pillow==11.3.0

# Der Konverter wird beim Deploy in den Kontext kopiert.
COPY tools_local /app/tools_local
# Der Font-Konverter, den make_fonts.py aufruft.
COPY lib /app/lib

# Der Konverter importiert flach, sein Verzeichnis steht deshalb im Pfad.
ENV PYTHONPATH=/app:/app/tools_local/study
ENV PYTHONUNBUFFERED=1

WORKDIR /app
COPY bridge /app/bridge

# Aus dem Internet erreichbar und mit Zugangsdaten: nicht als root.
RUN useradd --uid 10002 --no-create-home --shell /usr/sbin/nologin ankibridge \
 && mkdir -p /data && chown -R 10002:10002 /data /app
USER 10002:10002

EXPOSE 8080
# Kein --workers: die Sperre pro Nutzer gilt nur bei einem Worker.
CMD ["uvicorn", "bridge.app:app", "--host", "0.0.0.0", "--port", "8080", "--timeout-keep-alive", "75"]
