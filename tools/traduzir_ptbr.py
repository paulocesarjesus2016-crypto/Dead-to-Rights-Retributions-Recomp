#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Gerador do overlay de traducao PT-BR para Dead to Rights: Retribution Recomp.

O que faz:
  * le os pacotes .xen de game/Packages/us (somente leitura);
  * localiza as tabelas de strings dentro do primeiro stream comprimido (zlib);
  * traduz as strings unicas via Google Translate (translate_a/single) com cache em
    disco, mascara glifos especiais (U+E000..U+E0FF -> {G0}..) e remove U+200B;
  * aplica a traducao NO MESMO SLOT UTF-16 da string original quando ela cabe no
    orcamento de caracteres original (traducao in-place, sem mover offsets);
  * recompacta apenas o stream 1 (zlib nivel 9), atualiza o tamanho comprimido no
    cabecalho e preserva o stream 2 / padding / cauda byte a byte;
  * grava somente os .xen modificados em traducao_ptbr/Packages/us/ e um relatorio
    em traducao_ptbr/relatorio_ptbr.json. O diretorio game/ nunca e alterado.

Limitacao conhecida (por design): a traducao e PARCIAL. Textos em portugues costumam
ser mais longos que os ingleses; os que nao cabem no slot original sao mantidos em
ingles. Nao ha relocacao de offsets nesta versao.

Uso:
  python tools/traduzir_ptbr.py                 # traduz (rede) e gera o overlay
  python tools/traduzir_ptbr.py --offline       # usa apenas o cache local
  python tools/traduzir_ptbr.py --dry-run       # so calcula estatisticas
  python tools/traduzir_ptbr.py --workers 1 --max-retries 3
"""

from __future__ import annotations

import argparse
import concurrent.futures
import json
import os
import re
import struct
import sys
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zlib
from collections import Counter

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)

BASE_PAT = b"\x00\x00\x00\x00\x00\x00\x04\x00"  # inicio do cabecalho da tabela
SIGN_PAT = b"\x00\x00\x00\x3c"                  # campo u32 = 0x3c em base+0x20
XEN_HEADER = 0x190
OFF_COMP1, OFF_UNCOMP1 = 0x140, 0x144
OFF_UNCOMP2, OFF_COMP2 = 0x178, 0x188
API_URL = "https://translate.googleapis.com/translate_a/single"
USER_AGENT = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
              "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36")
GLYPH_RE = re.compile("[\ue000-\ue0ff]")
TOKEN_RE = re.compile(r"\{\s*G(\d+)\s*\}")

# ---------------------------------------------------------------------------------------------
# .xen: leitura, deteccao de tabelas e reconstrucao
# ---------------------------------------------------------------------------------------------


class XenError(Exception):
    pass


def _decompress_stream(raw: bytes, off: int, comp_len: int, uncomp_len: int) -> bytes:
    d = zlib.decompressobj()
    try:
        out = d.decompress(raw[off:off + comp_len]) + d.flush()
    except zlib.error as exc:
        raise XenError(f"stream em {off:#x} invalido: {exc}") from exc
    if len(out) != uncomp_len or d.unused_data:
        raise XenError(
            f"stream em {off:#x}: comp={comp_len} uncomp={uncomp_len} "
            f"obtido={len(out)} unused={len(d.unused_data)}")
    return out


def parse_xen(raw: bytes) -> dict:
    """Devolve {header, streams:[{off, comp_len, uncomp_len, blob}]}."""
    if len(raw) < XEN_HEADER:
        raise XenError("arquivo menor que o cabecalho 0x190")
    comp1, uncomp1 = struct.unpack_from(">II", raw, OFF_COMP1)
    if comp1 == 0 or XEN_HEADER + comp1 > len(raw):
        raise XenError("tamanho comprimido do stream 1 invalido")
    streams = [{
        "off": XEN_HEADER,
        "comp_len": comp1,
        "uncomp_len": uncomp1,
        "blob": _decompress_stream(raw, XEN_HEADER, comp1, uncomp1),
    }]
    comp2 = struct.unpack_from(">I", raw, OFF_COMP2)[0]
    uncomp2 = struct.unpack_from(">I", raw, OFF_UNCOMP2)[0]
    if comp2:
        pos = XEN_HEADER + comp1
        while pos < len(raw) and raw[pos] == 0:
            pos += 1
        if pos + comp2 > len(raw):
            raise XenError("stream 2 fora dos limites do arquivo")
        streams.append({
            "off": pos,
            "comp_len": comp2,
            "uncomp_len": uncomp2,
            "blob": _decompress_stream(raw, pos, comp2, uncomp2),
        })
    return {"header": raw[:XEN_HEADER], "streams": streams}


def rebuild_xen(raw: bytes, parsed: dict, new_blob: bytes) -> bytes:
    """Recompacta o stream 1 e preserva padding, stream 2 e cauda originais."""
    s1 = parsed["streams"][0]
    uncomp1 = struct.unpack_from(">I", raw, OFF_UNCOMP1)[0]
    if len(new_blob) != uncomp1:
        raise XenError(f"stream 1 mudou de tamanho ({len(new_blob)} != {uncomp1})")
    comp1 = zlib.compress(new_blob, 9)
    header = bytearray(parsed["header"])
    struct.pack_into(">I", header, OFF_COMP1, len(comp1))
    end_old_s1 = s1["off"] + s1["comp_len"]
    if len(parsed["streams"]) > 1:
        s2_off = parsed["streams"][1]["off"]
        gap_and_rest = raw[end_old_s1:s2_off] + raw[s2_off:]
    else:
        gap_and_rest = raw[end_old_s1:]
    out = bytes(header) + comp1 + gap_and_rest
    # sanity check: o arquivo reconstruido precisa ser lido de volta
    check = parse_xen(out)
    if len(check["streams"]) != len(parsed["streams"]):
        raise XenError("reconstrucao alterou a quantidade de streams")
    if check["streams"][0]["blob"] != new_blob:
        raise XenError("roundtrip do stream 1 divergiu")
    for old_s, new_s in zip(parsed["streams"][1:], check["streams"][1:]):
        if old_s["blob"] != new_s["blob"]:
            raise XenError("roundtrip do stream 2 divergiu")
    return out


def _text_ok(txt: str) -> bool:
    for ch in txt:
        o = ord(ch)
        if o < 0x20 and ch not in "\n\r\t":
            return False
        if 0xD800 <= o <= 0xDFFF:
            return False
    return True


def read_record(blob: bytes, base: int, pos: int):
    f0, f1, f2, f3, f4, f5 = struct.unpack_from(">6I", blob, pos)
    if f1 > 4096:
        return None
    sp = base + f0
    end = sp + 2 * (f1 + 1)
    if f0 > len(blob) or end > len(blob):
        return None
    if f1:
        if blob[end - 2:end] != b"\x00\x00":
            return None
        try:
            txt = blob[sp:end - 2].decode("utf-16-be")
        except UnicodeDecodeError:
            return None
        if not _text_ok(txt):
            return None
    else:
        if blob[sp:sp + 2] != b"\x00\x00":
            return None
        txt = ""
    return {"pos": pos, "f0": f0, "len": f1, "hash": f3, "f5": f5,
            "sp": sp, "end": end, "text": txt}


def detect_tables(blob: bytes) -> list:
    """Cada tabela tem cabecalho de 0x28 bytes em 'base': u32@base+0x24 = ultimo indice,
    seguido de (indice+1) registros de 24 bytes a partir de base+0x28."""
    tables = []
    n = len(blob)
    i = 0
    while True:
        base = blob.find(BASE_PAT, i)
        if base < 0:
            break
        i = base + 1
        if base + 0x28 > n or blob[base + 0x20:base + 0x24] != SIGN_PAT:
            continue
        last_idx = struct.unpack_from(">I", blob, base + 0x24)[0]
        count = last_idx + 1
        if count < 3 or base + 0x28 + 24 * count > n:
            continue
        recs = []
        for k in range(count):
            rec = read_record(blob, base, base + 0x28 + 24 * k)
            if rec is None:
                recs = None
                break
            recs.append(rec)
        if recs is None:
            continue
        if sum(1 for r in recs if r["len"] > 0) < 2:
            continue
        tables.append({"base": base, "start": base + 0x28, "count": count, "records": recs})
    return tables


# ---------------------------------------------------------------------------------------------
# Texto: mascaramento, heuristicas e validacao
# ---------------------------------------------------------------------------------------------


def mask_source(src: str) -> str:
    """Remove U+200B e troca glifos da area privada U+E000..U+E0FF por {G0}..{G255}."""
    t = src.replace("\u200b", "")
    return GLYPH_RE.sub(lambda m: "{G%d}" % (ord(m.group(0)) - 0xE000), t)


def split_edges(src: str):
    """Separa espacos nas pontas (sem contar U+200B) do miolo mascarado."""
    clean = src.replace("\u200b", "")
    stripped_l = clean.lstrip(" \t\r\n")
    lead = clean[:len(clean) - len(stripped_l)]
    stripped_r = clean.rstrip(" \t\r\n")
    trail = clean[len(stripped_r):]
    return lead, mask_source(src).strip(), trail


def skip_reason(src: str):
    clean = src.replace("\u200b", "").strip()
    if not clean:
        return "vazia"
    if not re.search(r"[A-Za-z]", clean):
        return "sem_letras"
    if "{" in src or "}" in src:
        return "chaves_literais"
    if re.fullmatch(r"[a-z0-9]+(?:[_.][a-z0-9]+)+", clean):
        return "identificador"
    if re.fullmatch(r"(?:%[0-9.\-+]*[sdfuxX]|[\s\W_])+", clean):
        return "formato"
    return None


def utf16_len(s: str) -> int:
    return len(s.encode("utf-16-be")) // 2


def decode_translation(pt_raw: str, src_glyphs: list):
    """Limpa a saida do tradutor e devolve (texto, glifos_usados) ou (None, motivo)."""
    t = pt_raw.replace("\u200b", "").replace("\u00a0", " ")
    t = t.replace("\r", "")
    used = []

    def rep(m):
        gi = int(m.group(1))
        used.append(gi)
        return chr(0xE000 + gi)

    t = TOKEN_RE.sub(rep, t)
    if "{" in t or "}" in t:
        return None, "glifos_divergentes"
    if sorted(used) != sorted(src_glyphs):
        return None, "glifos_divergentes"
    t = re.sub(r"[ \t]{2,}", " ", t).strip()
    return t, None


def build_verdicts(unique: list, cache: dict) -> tuple:
    """Decide, por string unica, se a traducao pode ser aplicada in-place."""
    verdicts = {}
    stats = Counter()
    for src in unique:
        reason = skip_reason(src)
        if reason:
            stats["ignorada_" + reason] += 1
            continue
        stats["elegivel"] += 1
        lead, key, trail = split_edges(src)
        if not key:
            stats["ignorada_vazia"] += 1
            continue
        entry = cache.get(key)
        if not isinstance(entry, dict) or not isinstance(entry.get("pt"), str) or not entry["pt"]:
            verdicts[src] = ("sem_traducao", None)
            stats["sem_traducao"] += 1
            continue
        src_glyphs = [ord(ch) - 0xE000 for ch in src if 0xE000 <= ord(ch) <= 0xE0FF]
        body, err = decode_translation(entry["pt"], src_glyphs)
        if err:
            verdicts[src] = (err, None)
            stats[err] += 1
            continue
        final = lead + body + trail
        if final == src:
            verdicts[src] = ("igual", None)
            stats["igual"] += 1
            continue
        if utf16_len(final) > utf16_len(src):
            verdicts[src] = ("nao_cabe", None)
            stats["nao_cabe"] += 1
            continue
        verdicts[src] = ("ok", final)
        stats["cabe"] += 1
    return verdicts, stats


# ---------------------------------------------------------------------------------------------
# Traducao online + cache
# ---------------------------------------------------------------------------------------------


def load_cache(path: str) -> dict:
    try:
        with open(path, "r", encoding="utf-8") as fh:
            data = json.load(fh)
        if isinstance(data, dict):
            return data
    except (OSError, ValueError):
        pass
    return {}


def save_cache(path: str, cache: dict) -> None:
    os.makedirs(os.path.dirname(os.path.abspath(path)), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as fh:
        json.dump(cache, fh, ensure_ascii=False)
    os.replace(tmp, path)


def fetch_translation(text: str, timeout: float) -> str:
    params = [("client", "gtx"), ("sl", "en"), ("tl", "pt-BR"), ("dt", "t"), ("q", text)]
    data = urllib.parse.urlencode(params).encode("utf-8")
    req = urllib.request.Request(API_URL, data=data, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        payload = json.loads(resp.read().decode("utf-8"))
    out = "".join(seg[0] for seg in payload[0] if seg and seg[0])
    if not out.strip():
        raise ValueError("resposta vazia do tradutor")
    return out


def translate_missing(keys: list, cache: dict, cache_path: str, workers: int,
                      timeout: float, retries: int) -> dict:
    """Traduz as chaves ausentes do cache. Devolve estatisticas da rede."""
    result = {"pedidas": len(keys), "obtidas": 0, "falhas": 0, "abortadas": 0,
              "rede_indisponivel": False}
    if not keys:
        return result
    lock = threading.Lock()
    abort = threading.Event()
    state = {"streak": 0, "desde_save": 0}

    def one(key: str):
        if abort.is_set():
            return key, None, "abortado"
        delay = 2.0
        last_err = ""
        for attempt in range(retries + 1):
            if abort.is_set():
                return key, None, "abortado"
            try:
                pt = fetch_translation(key, timeout)
                with lock:
                    state["streak"] = 0
                return key, pt, None
            except urllib.error.HTTPError as exc:
                last_err = f"HTTP {exc.code}"
                if exc.code == 429:
                    with lock:
                        state["streak"] += 1
                        if state["streak"] >= max(6, workers * 3):
                            abort.set()
                    retry_after = exc.headers.get("Retry-After") if exc.headers else None
                    wait = float(retry_after) if retry_after and retry_after.isdigit() else delay
                    if abort.is_set():
                        return key, None, last_err
                    time.sleep(min(wait, 20.0))
                elif 500 <= exc.code < 600:
                    time.sleep(delay)
                else:
                    return key, None, last_err
            except Exception as exc:  # timeout, DNS, JSON invalido...
                last_err = type(exc).__name__
                time.sleep(delay)
            delay = min(delay * 2.0, 20.0)
        with lock:
            state["streak"] += 1
            if state["streak"] >= max(6, workers * 3):
                abort.set()
        return key, None, last_err

    t0 = time.time()
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, workers)) as pool:
        futures = [pool.submit(one, k) for k in keys]
        for fut in concurrent.futures.as_completed(futures):
            key, pt, err = fut.result()
            done += 1
            with lock:
                if pt is not None:
                    cache[key] = {"pt": pt}
                    result["obtidas"] += 1
                    state["desde_save"] += 1
                elif err == "abortado":
                    result["abortadas"] += 1
                else:
                    result["falhas"] += 1
                if state["desde_save"] >= 25:
                    save_cache(cache_path, cache)
                    state["desde_save"] = 0
            if done % 100 == 0 or done == len(keys):
                print(f"  traducao: {done}/{len(keys)} obtidas={result['obtidas']} "
                      f"falhas={result['falhas']} abortadas={result['abortadas']} "
                      f"({time.time() - t0:.1f}s)", flush=True)
    save_cache(cache_path, cache)
    result["rede_indisponivel"] = abort.is_set()
    return result


# ---------------------------------------------------------------------------------------------
# Aplicacao in-place e gravacao do overlay
# ---------------------------------------------------------------------------------------------


def apply_to_file(name: str, raw: bytes, verdicts: dict, stats: Counter) -> tuple:
    """Aplica as traducoes no stream 1. Devolve (bytes_novos, ocorrencias_aplicadas, parsed)."""
    parsed = parse_xen(raw)
    blob = bytearray(parsed["streams"][0]["blob"])
    tables = detect_tables(bytes(blob))
    applied = 0
    for table in tables:
        recs = table["records"]
        region_start = table["start"] + 24 * table["count"]
        # intervalos de todas as strings nao vazias para detectar sobreposicao
        spans = sorted((r["sp"], r["end"], r["pos"]) for r in recs if r["len"] > 0)
        overlap = set()
        for (s1, e1, p1), (s2, e2, p2) in zip(spans, spans[1:]):
            if s2 < e1:
                overlap.add(p1)
                overlap.add(p2)
        for rec in recs:
            if rec["len"] == 0:
                continue
            verdict, new_text = verdicts.get(rec["text"], ("sem_traducao", None))
            if verdict != "ok" or new_text is None:
                continue
            if rec["pos"] in overlap or rec["sp"] < region_start:
                stats["ocorrencia_slot_invalido"] += 1
                continue
            nlen = utf16_len(new_text)
            if 2 * (nlen + 1) > (rec["end"] - rec["sp"]):
                stats["ocorrencia_nao_cabe"] += 1
                continue
            slot = new_text.encode("utf-16-be") + b"\x00\x00"
            slot += b"\x00" * ((rec["end"] - rec["sp"]) - len(slot))
            blob[rec["sp"]:rec["end"]] = slot
            struct.pack_into(">I", blob, rec["pos"] + 4, nlen)
            applied += 1
    new_raw = raw
    if applied:
        new_raw = rebuild_xen(raw, parsed, bytes(blob))
    return new_raw, applied, parsed


def main(argv=None) -> int:
    for stream in (sys.stdout, sys.stderr):
        try:
            stream.reconfigure(encoding="utf-8", errors="replace")
        except Exception:
            pass

    ap = argparse.ArgumentParser(
        description="Gera overlay de traducao PT-BR (parcial, in-place) em traducao_ptbr/.")
    ap.add_argument("--game", default=os.path.join(REPO_ROOT, "game", "Packages", "us"),
                    help="pasta com os .xen originais (padrao: game/Packages/us)")
    ap.add_argument("--out", default=os.path.join(REPO_ROOT, "traducao_ptbr"),
                    help="pasta de saida do overlay (padrao: traducao_ptbr)")
    ap.add_argument("--cache", default=os.path.join(SCRIPT_DIR, ".cache", "traducao_ptbr.json"),
                    help="arquivo de cache de traducoes (padrao: tools/.cache/traducao_ptbr.json)")
    ap.add_argument("--workers", type=int, default=2, help="threads de traducao (padrao: 2)")
    ap.add_argument("--timeout", type=float, default=20.0, help="timeout HTTP em segundos")
    ap.add_argument("--max-retries", type=int, default=3, help="tentativas por string")
    ap.add_argument("--offline", action="store_true", help="nao acessa a rede; usa so o cache")
    ap.add_argument("--dry-run", action="store_true", help="calcula estatisticas sem gravar overlay")
    args = ap.parse_args(argv)

    game_dir = os.path.abspath(args.game)
    out_dir = os.path.abspath(args.out)
    cache_path = os.path.abspath(args.cache)
    if not os.path.isdir(game_dir):
        print(f"ERRO: pasta do jogo nao encontrada: {game_dir}", file=sys.stderr)
        return 1

    # 1) le os arquivos e coleta strings unicas
    files = {}
    unique_order = []
    unique_seen = {}
    rec_total = 0
    rec_nonempty = 0
    tables_total = 0
    stubs = 0
    for name in sorted(os.listdir(game_dir)):
        if not name.lower().endswith(".xen"):
            continue
        path = os.path.join(game_dir, name)
        if not os.path.isfile(path):
            continue
        try:
            raw = open(path, "rb").read()
            if len(raw) < XEN_HEADER:
                stubs += 1
                continue
            comp1, comp2 = struct.unpack_from(">I", raw, OFF_COMP1)[0], struct.unpack_from(">I", raw, OFF_COMP2)[0]
            if comp1 == 0 and comp2 == 0:
                stubs += 1  # pacote stub vazio do jogo (sem streams zlib)
                continue
            parsed = parse_xen(raw)
        except (OSError, XenError) as exc:
            print(f"AVISO: {name}: {exc}", file=sys.stderr)
            continue
        tables = detect_tables(parsed["streams"][0]["blob"])
        files[name] = {"raw": raw, "parsed": parsed, "tables": tables}
        if not tables:
            continue
        tables_total += len(tables)
        for table in tables:
            for rec in table["records"]:
                rec_total += 1
                if rec["len"] == 0:
                    continue
                rec_nonempty += 1
                if rec["text"] not in unique_seen:
                    unique_seen[rec["text"]] = len(unique_order)
                    unique_order.append(rec["text"])

    print(f"Arquivos .xen: {len(files)} | com tabelas: "
          f"{sum(1 for f in files.values() if f['tables'])} | tabelas: {tables_total}"
          + (f" | stubs vazios ignorados: {stubs}" if stubs else ""))
    print(f"Registros: {rec_total} ({rec_nonempty} com texto) | strings unicas: {len(unique_order)}")

    # 2) cache + traducao das chaves faltantes
    cache = load_cache(cache_path)
    if not isinstance(cache, dict):
        cache = {}
    eligible_keys = []
    skip_stats = Counter()
    for src in unique_order:
        reason = skip_reason(src)
        if reason:
            skip_stats["ignorada_" + reason] += 1
            continue
        _, key, _ = split_edges(src)
        if key:
            eligible_keys.append(key)
    eligible_keys = sorted(set(eligible_keys))
    missing = [k for k in eligible_keys
               if not (isinstance(cache.get(k), dict) and isinstance(cache[k].get("pt"), str))]
    print(f"Strings elegiveis: {len(eligible_keys)} | no cache: "
          f"{len(eligible_keys) - len(missing)} | faltando: {len(missing)}")
    net = {"pedidas": 0, "obtidas": 0, "falhas": 0, "abortadas": 0, "rede_indisponivel": False}
    if missing and not args.offline:
        print(f"Traduzindo {len(missing)} strings (workers={max(1, args.workers)})...", flush=True)
        net = translate_missing(missing, cache, cache_path, max(1, args.workers),
                                args.timeout, max(0, args.max_retries))
        if net["rede_indisponivel"]:
            print("AVISO: tradutor bloqueou as requisicoes (HTTP 429). "
                  "As strings ja traduzidas ficaram no cache; rode de novo mais tarde.")
    elif missing:
        print(f"Modo offline: {len(missing)} strings sem traducao no cache serao mantidas em ingles.")
    still_missing = [k for k in eligible_keys
                     if not (isinstance(cache.get(k), dict) and isinstance(cache[k].get("pt"), str))]
    print(f"Strings ainda sem traducao no cache: {len(still_missing)}")

    # 3) veredito por string unica
    verdicts, vstats = build_verdicts(unique_order, cache)
    vstats.update(skip_stats)
    oc = Counter()
    for src in unique_order:
        verdict, _ = verdicts.get(src, ("ignorada", None))
        oc[verdict] += 1
    print("Strings unicas -> " + " | ".join(
        f"{k}={v}" for k, v in sorted(oc.items()) if v))
    if skip_stats:
        print("Ignoradas -> " + " | ".join(f"{k.replace('ignorada_', '')}={v}"
                                            for k, v in sorted(skip_stats.items())))

    # 4) aplica e grava
    out_pkg = os.path.join(out_dir, "Packages", "us")
    report_files = []
    written = []
    total_occ = 0
    if not args.dry_run:
        os.makedirs(out_pkg, exist_ok=True)
    for name, info in files.items():
        if not info["tables"]:
            continue
        try:
            new_raw, applied, parsed = apply_to_file(name, info["raw"], verdicts, vstats)
        except XenError as exc:
            print(f"ERRO ao processar {name}: {exc}", file=sys.stderr)
            report_files.append({"arquivo": name, "erro": str(exc)})
            continue
        total_occ += applied
        out_name = os.path.join(out_pkg, name)
        changed = bool(applied) and new_raw != info["raw"]
        if not args.dry_run:
            if changed:
                with open(out_name, "wb") as fh:
                    fh.write(new_raw)
                written.append(name)
            elif os.path.isfile(out_name):
                os.remove(out_name)  # overlay antigo sem traducoes aplicaveis
        comp1_old = struct.unpack_from(">I", info["raw"], OFF_COMP1)[0]
        comp1_new = struct.unpack_from(">I", new_raw, OFF_COMP1)[0]
        report_files.append({
            "arquivo": name, "tabelas": len(info["tables"]),
            "ocorrencias_aplicadas": applied, "gravado": changed and not args.dry_run,
            "tamanho_origem": len(info["raw"]), "tamanho_saida": len(new_raw),
            "stream1_comprimido_origem": comp1_old, "stream1_comprimido_saida": comp1_new,
            "stream2_preservado": len(parsed["streams"]) > 1,
        })

    report = {
        "ferramenta": "tools/traduzir_ptbr.py",
        "data_utc": time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        "modo": "dry-run" if args.dry_run else ("offline" if args.offline else "online"),
        "jogo_dir": game_dir,
        "saida_dir": out_dir,
        "arquivos_xen": len(files),
        "arquivos_stub_vazios": stubs,
        "arquivos_com_tabelas": sum(1 for f in files.values() if f["tables"]),
        "tabelas": tables_total,
        "registros_total": rec_total,
        "registros_com_texto": rec_nonempty,
        "strings_unicas": len(unique_order),
        "rede": net,
        "strings_sem_traducao_no_cache": len(still_missing),
        "strings": dict(sorted(vstats.items())),
        "vereditos_unicos": dict(sorted(oc.items())),
        "ocorrencias_aplicadas": total_occ,
        "arquivos_gravados": written,
        "arquivos": report_files,
        "limitacao": ("Traducao parcial in-place: so aplica strings cuja traducao cabe no "
                      "mesmo slot UTF-16 do original; as demais permanecem em ingles."),
    }
    if not args.dry_run:
        os.makedirs(out_dir, exist_ok=True)
        report_path = os.path.join(out_dir, "relatorio_ptbr.json")
        with open(report_path, "w", encoding="utf-8") as fh:
            json.dump(report, fh, ensure_ascii=False, indent=2)
        print(f"Overlay gravado em: {out_pkg}")
        print(f"Arquivos .xen gravados: {len(written)} | ocorrencias traduzidas: {total_occ}")
        print(f"Relatorio: {report_path}")
    else:
        print(f"Dry-run: {total_occ} ocorrencias seriam traduzidas "
              f"({sum(1 for f in report_files if f.get('ocorrencias_aplicadas'))} arquivos).")

    return 2 if still_missing else 0


if __name__ == "__main__":
    sys.exit(main())
