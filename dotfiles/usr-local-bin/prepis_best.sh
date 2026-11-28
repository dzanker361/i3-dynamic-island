#!/bin/bash

# ====================================================================
# DÁVKOVÝ PŘEPIS AUDIO SOUBORŮ - macOS (Intel), nejlepší dostupná přesnost
# whisper-ctranslate2, model large-v3, int8 na CPU
#
# Použití:   ./prepis_best.sh                 (přepíše audio v aktuálním adresáři)
# Jiný model: MODEL=medium ./prepis_best.sh   (rychlejší, méně přesný)
#             MODEL=large-v3-turbo ./prepis_best.sh  (cca 4x rychlejší než large-v3)
# ====================================================================

MODEL="${MODEL:-large-v3}"
LANG_CODE="${LANG_CODE:-cs}"
BEAM="${BEAM:-5}"

# Počet vláken = fyzická jádra (hyperthreading u Whisperu spíš škodí)
THREADS="${THREADS:-$(sysctl -n hw.physicalcpu 2>/dev/null || echo 2)}"

# Kontrola závislostí
for cmd in ffmpeg whisper-ctranslate2; do
  command -v "$cmd" >/dev/null 2>&1 || {
    echo "Chybí příkaz: $cmd"
    echo "  brew install ffmpeg pipx && pipx install whisper-ctranslate2 && pipx ensurepath"
    exit 1
  }
done

# Zabrání uspání Macu během dlouhého přepisu (caffeinate je součástí macOS)
if [ -z "$CAFFEINATED" ] && command -v caffeinate >/dev/null 2>&1; then
  export CAFFEINATED=1
  exec caffeinate -i "$0" "$@"
fi

shopt -s nullglob nocaseglob
FILES=(*.wav *.mp3 *.m4a *.flac *.ogg *.mp4 *.mkv)
TOTAL=${#FILES[@]}

if [ "$TOTAL" -eq 0 ]; then
  echo "V aktuálním adresáři nebyly nalezeny žádné audio soubory."
  exit 1
fi

echo "===================================================="
echo "  HROMADNÝ PŘEPIS AUDIO SOUBORŮ (NEJVYŠŠÍ PŘESNOST)"
echo "  Nalezeno souborů: $TOTAL"
echo "  Model: $MODEL | CPU int8 | Vlákna: $THREADS | Beam: $BEAM"
echo "===================================================="
echo ""

TMPDIR_WORK="$(mktemp -d)"
trap 'rm -rf "$TMPDIR_WORK"' EXIT

INDEX=0
FAILED=0

for INPUT in "${FILES[@]}"; do
  INDEX=$((INDEX + 1))
  NAME="${INPUT%.*}"
  OUTPUT_TXT="${NAME}.txt"

  if [ -f "$OUTPUT_TXT" ]; then
    echo "[$INDEX/$TOTAL] Přeskakuji (už existuje): $OUTPUT_TXT"
    continue
  fi

  echo "[$INDEX/$TOTAL] Zpracovávám: $INPUT"

  CONV_WAV="$TMPDIR_WORK/${NAME}.wav"

  # 1. Převod na 16 kHz mono PCM
  echo "   [1/2] Převádím audio na 16 kHz mono..."
  if ! ffmpeg -y -i "$INPUT" -vn -ar 16000 -ac 1 -c:a pcm_s16le \
       "$CONV_WAV" -loglevel error; then
    echo "   ✗ Převod selhal: $INPUT"
    FAILED=$((FAILED + 1))
    continue
  fi

  # 2. Přepis
  echo "   [2/2] Přepisuji text (model $MODEL)..."
  START=$(date +%s)

  if ! whisper-ctranslate2 "$CONV_WAV" \
      --device cpu \
      --compute_type int8 \
      --model "$MODEL" \
      --language "$LANG_CODE" \
      --beam_size "$BEAM" \
      --vad_filter True \
      --condition_on_previous_text False \
      --output_format txt \
      --output_dir "$TMPDIR_WORK" \
      --threads "$THREADS"; then
    echo "   ✗ Přepis selhal: $INPUT"
    rm -f "$CONV_WAV"
    FAILED=$((FAILED + 1))
    continue
  fi

  END=$(date +%s)
  ELAPSED=$((END - START))

  if [ -f "$TMPDIR_WORK/${NAME}.txt" ]; then
    mv "$TMPDIR_WORK/${NAME}.txt" "$OUTPUT_TXT"
  else
    echo "   ✗ Výstupní soubor nevznikl: $INPUT"
    rm -f "$CONV_WAV"
    FAILED=$((FAILED + 1))
    continue
  fi
  rm -f "$CONV_WAV"

  echo "   ✓ Hotovo za $((ELAPSED / 60))m $((ELAPSED % 60))s"
  echo "   Výstup: $OUTPUT_TXT"
  echo "----------------------------------------------------"
done

echo ""
echo "===================================================="
if [ "$FAILED" -eq 0 ]; then
  echo "✓ HOTOVO: Všechny soubory byly zpracovány."
else
  echo "⚠ HOTOVO: $FAILED souborů selhalo."
fi
echo "===================================================="
