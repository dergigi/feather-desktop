"""Translate one request on the CPU using installed Argos model files."""

import json
import os
from pathlib import Path
import re
import sys


# Translate only the prose between references. Keep identifiers intact even
# when the model would reorder words, change their case or insert spaces.
SEPARATORS = re.compile(
    r"([\r\n]+|```[\s\S]*?```|`[^`\r\n]+`"
    r"|(?:https?://|www\.|nostr:|blossom:|lightning:|mailto:)[^\s<>]+"
    r"|\b(?:npub|note|nprofile|nevent|naddr|nrelay|nsec|nembed)1[a-z0-9]+"
    r"|\b[\w.+-]{1,64}@[\w.-]{1,255}|(?<!\w)[@#][\w.-]+|:\w+:"
    r"|(?<=[.!?…])[^\S\r\n]+|(?<=[。！？]))",
    re.IGNORECASE,
)


def models():
    home = Path(os.getenv("XDG_DATA_HOME") or Path.home() / ".local/share")
    argos = Path(os.getenv("ARGOS_PACKAGES_DIR") or home / "argos-translate/packages")
    pairs = {}
    for root in (home / "feather-desktop/translation/models", argos):
        for path in sorted(root.glob("*/metadata.json")):
            folder = path.parent
            if folder.name.startswith("."):
                continue
            try:
                if path.stat().st_size > 65536:
                    continue
                metadata = json.loads(path.read_text(encoding="utf-8"))
                pair = metadata["from_code"], metadata["to_code"]
                if (metadata.get("type", "translate") == "translate"
                        and any((folder / name).is_file() for name in ("sentencepiece.model", "bpe.model"))
                        and (folder / "model/model.bin").is_file()):
                    pairs.setdefault(pair, (folder, metadata))
            except (OSError, KeyError, ValueError, TypeError):
                continue
    return pairs


def tokenizer(folder, metadata):
    # Argos packages ship one of two incompatible vocabularies. Use the
    # source language for punctuation and the target language for spacing.
    spm = folder / "sentencepiece.model"
    if spm.is_file():
        import sentencepiece
        processor = sentencepiece.SentencePieceProcessor(model_file=str(spm))
        return (processor.encode_as_pieces,
                lambda tokens: processor.decode_pieces(tokens).replace("▁", " "),
                lambda tokens, i: tokens[i].startswith("▁"))

    from sacremoses.normalize import MosesPunctNormalizer
    from sacremoses.tokenize import MosesDetokenizer, MosesTokenizer
    from subword_nmt.apply_bpe import BPE
    normalize = MosesPunctNormalizer(lang=metadata["from_code"]).normalize
    tokenize = MosesTokenizer(lang=metadata["from_code"]).tokenize
    detokenize = MosesDetokenizer(lang=metadata["to_code"]).detokenize
    with (folder / "bpe.model").open(encoding="utf-8") as codes:
        bpe = BPE(codes)
    return (lambda text: bpe.segment_tokens(tokenize(normalize(text))),
            lambda tokens: detokenize(" ".join(tokens).replace("@@ ", "").split()),
            lambda tokens, i: not tokens[i - 1].endswith("@@"))


def chunks(tokens, boundary):
    # Keep unusually long sentences under the model's input limit without
    # dropping their tail. Prefer a word boundary near the cut.
    start = 0
    while start < len(tokens):
        end = min(start + 192, len(tokens))
        if end < len(tokens):
            end = next((i for i in range(end, end - 48, -1) if boundary(tokens, i)), end)
        yield tokens[start:end]
        start = end


def translate_parts(parts, indexes, model):
    import ctranslate2
    folder, metadata = model
    prefix = metadata.get("target_prefix") or ""
    encode, decode, boundary = tokenizer(folder, metadata)
    engine = ctranslate2.Translator(str(folder / "model"), device="cpu",
                                   inter_threads=1, intra_threads=min(4, os.cpu_count() or 1))
    jobs = []
    for index in indexes:
        tokens = encode(parts[index].strip())
        if not tokens:
            raise ValueError
        jobs.extend((index, chunk) for chunk in chunks(tokens, boundary))

    output = {index: [] for index in indexes}
    size = 0
    for offset in range(0, len(jobs), 32):
        batch = jobs[offset:offset + 32]
        results = engine.translate_batch(
            [tokens for _, tokens in batch],
            target_prefix=[[prefix] for _ in batch] if prefix else None,
            batch_type="tokens", max_batch_size=512, max_decoding_length=512,
            beam_size=2, replace_unknowns=True,
        )
        for (index, _), result in zip(batch, results, strict=True):
            tokens = result.hypotheses[0]
            if len(tokens) >= 512:
                raise ValueError
            if prefix and tokens[:1] == [prefix]:
                tokens = tokens[1:]
            text = decode(tokens).strip()
            size += len(text)
            if not text or size > 80000:
                raise ValueError
            output[index].append(text)
    for index, translated in output.items():
        original = parts[index]
        parts[index] = original.replace(original.strip(), " ".join(translated), 1)


def translate(request):
    text = request["text"]
    target = request["target"].split("-")[0].lower()
    if not text.strip() or len(text) > 20000 or not re.fullmatch("[a-z]{2,3}", target):
        return {"error": "failed"}
    from lingua import LanguageDetectorBuilder

    parts = SEPARATORS.split(text)
    indexes = [i for i in range(0, len(parts), 2) if any(map(str.isalpha, parts[i]))]
    detector = LanguageDetectorBuilder.from_all_languages().with_low_accuracy_mode().build()
    language = detector.detect_language_of(" ".join(parts[i] for i in indexes))
    if language is None:
        return {"error": "failed"}
    source = language.iso_code_639_1.name.lower()
    if source == target:
        return {"text": text}
    pairs = models()
    if (source, target) in pairs:
        translate_parts(parts, indexes, pairs[source, target])
    elif (source, "en") in pairs and ("en", target) in pairs:
        translate_parts(parts, indexes, pairs[source, "en"])
        translate_parts(parts, indexes, pairs["en", target])
    else:
        return {"error": "unavailable", "language": source}
    result = "".join(parts)
    if len(result) > 80000:
        return {"error": "failed"}
    return {"text": result}


if __name__ == "__main__":
    try:
        # A JSON-escaped UTF-16 code unit can take up to six bytes.
        data = sys.stdin.buffer.read(128001)
        if len(data) > 128000:
            raise ValueError
        reply = translate(json.loads(data))
    except ImportError:
        reply = {"error": "setup"}
    except Exception:
        # Exceptions from tokenizers and model loaders may include private text.
        reply = {"error": "failed"}
    sys.stdout.buffer.write(json.dumps(reply, ensure_ascii=False).encode("utf-8") + b"\n")
