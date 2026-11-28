#!/usr/bin/env bash
set -euo pipefail

# --- Konfigurace ---
REMOTE_NAME="gdrive"
# ID složky na Google Drive (nebo relativní cesta v rámci disku, např. "AI - KNOWLEDGE")
REMOTE_FOLDER_ID="12WFFWHGCRRFTbeLZbmYzTsAJ_zG8iFVy"
LOCAL_DIR="$HOME/Invest-Servis"
LOG_FILE="/tmp/sync_invest.log"

# Vytvoření lokálního adresáře, pokud neexistuje
mkdir -p "$LOCAL_DIR"

echo "[$(date '+%Y-%m-%d %H:%M:%S')] Spouštím synchronizaci ze složky Google Drive..." >>"$LOG_FILE"

# Stažení nových/změněných souborů z Drive do lokální složky
# Použití root_folder_id zajistí přístup přesně a jen do této složky
rclone sync "$REMOTE_NAME:" "$LOCAL_DIR" \
  --drive-root-folder-id="$REMOTE_FOLDER_ID" \
  --drive-export-formats="txt,docx,xlsx" \
  --update \
  --verbose >>"$LOG_FILE" 2>&1

echo "[$(date '+%Y-%m-%d %H:%M:%S')] Synchronizace dokončena." >>"$LOG_FILE"
