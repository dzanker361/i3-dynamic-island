#!/bin/bash
export PATH="/home/dl/.local/bin:$PATH"
# ====================================================================
# DÁVKOVÝ PŘEPIS AUDIO SOUBORŮ (whisper-ctranslate2 - model medium)
# 1. Čistý převod na 16 kHz mono (nízká spotřeba RAM, bez deformace hlasu)
# 2. Přesný přepis přes model medium
# ====================================================================

shopt -s nullglob
FILES=(*.wav)
TOTAL=${#FILES[@]}

if [ "$TOTAL" -eq 0 ]; then
  echo "V aktuálním adresáři nebyly nalezeny žádné soubory .wav."
  exit 1
fi

echo "===================================================="
echo "  HROMADNÝ PŘEPIS AUDIO SOUBORŮ (VYŠŠÍ PŘESNOST)"
echo "  Nalezeno souborů: $TOTAL"
echo "  Model: medium | Device: cpu | Vlákna: 4"
echo "===================================================="
echo ""

INDEX=1

for INPUT in "${FILES[@]}"; do
  # Přeskočit případné dočasné soubory
  if [[ "$INPUT" == *"_16k.wav"* ]]; then
    continue
  fi

  NAME="${INPUT%.*}"
  CONV_WAV="${NAME}_16k.wav"
  OUTPUT_TXT="${NAME}.txt"

  echo "[$INDEX/$TOTAL] Zpracovávám: $INPUT"

  # 1. Krok: Čistý převod na 16 kHz mono bez ořezu frekvencí
  echo "   [1/2] Převádím audio na 16 kHz mono (úspora RAM)..."
  ffmpeg -y -i "$INPUT" \
    -ar 16000 -ac 1 -c:a pcm_s16le \
    "$CONV_WAV" -loglevel error

  # 2. Krok: Přepis přes model medium
  echo "   [2/2] Přepisuji text (model medium)..."
  START=$(date +%s)

  whisper-ctranslate2 "$CONV_WAV" \
    --device cpu \
    --model medium \
    --language cs \
    --output_format txt \
    --threads 4

  END=$(date +%s)
  ELAPSED=$((END - START))

  # Přejmenování a úklid dočasného souboru
  if [ -f "${NAME}_16k.txt" ]; then
    mv "${NAME}_16k.txt" "$OUTPUT_TXT"
  fi
  rm -f "$CONV_WAV"

  echo "   ✓ Hotovo za $((ELAPSED / 60))m $((ELAPSED % 60))s"
  echo "   Výstup: $OUTPUT_TXT"
  echo "----------------------------------------------------"

  INDEX=$((INDEX + 1))
done

echo ""
echo "===================================================="
echo "✓ HOTOVO: Všechny soubory byly zpracovány."
echo "===================================================="
