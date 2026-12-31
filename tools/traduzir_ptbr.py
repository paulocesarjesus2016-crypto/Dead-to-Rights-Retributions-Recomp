#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""Gerador do overlay de traducao PT-BR para Dead to Rights: Retribution Recomp.

O que faz:
  * le os pacotes .xen de game/Packages/us (somente leitura);
  * localiza as tabelas de strings dentro do primeiro stream comprimido (zlib);
  * traduz as strings unicas via Google Translate (translate_a/single) - ou Bing
    Translator (--backend bing, fallback quando o Google bloqueia) - em lotes de
    marcadores HTML, com cache em disco, mascara glifos especiais
    (U+E000..U+E0FF -> {G0}..) e remove U+200B;
  * aplica a traducao NO MESMO SLOT UTF-16 da string original quando ela cabe no
    orcamento de caracteres original (traducao in-place, sem mover offsets);
  * recompacta apenas o stream 1 (zlib nivel 9), atualiza o tamanho comprimido no
    cabecalho e recalcula o padding de zeros para alinhar stream 2 e fim do arquivo
    a 16 bytes (como em todos os .xen originais), preservando o stream 2 byte a byte;
  * grava somente os .xen modificados em traducao_ptbr/Packages/us/ e um relatorio
    em traducao_ptbr/relatorio_ptbr.json. O diretorio game/ nunca e alterado.

Limitacao conhecida (por design): a traducao e PARCIAL. Textos em portugues costumam
ser mais longos que os ingleses; os que nao cabem no slot original sao mantidos em
ingles, exceto um conjunto de textos de UI com traducao manual curta (PT_MANUAIS),
como os rotulos do menu principal. O modo experimental --repack repactua o pool de
strings de cada tabela dentro da mesma regiao para aplicar tambem traducoes maiores
(nao validado em jogo).

Uso:
  python tools/traduzir_ptbr.py                 # traduz (rede) e gera o overlay
  python tools/traduzir_ptbr.py --backend bing  # usa o Bing Translator como tradutor
  python tools/traduzir_ptbr.py --offline       # usa apenas o cache local
  python tools/traduzir_ptbr.py --dry-run       # so calcula estatisticas
  python tools/traduzir_ptbr.py --offline --repack  # overlay experimental (repack)
  python tools/traduzir_ptbr.py --workers 1 --max-retries 3
"""

from __future__ import annotations

import argparse
import concurrent.futures
import html
import http.cookiejar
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
XEN_ALIGN = 16
OFF_COMP1, OFF_UNCOMP1 = 0x140, 0x144
OFF_UNCOMP2, OFF_COMP2 = 0x178, 0x188
API_URL = "https://translate.googleapis.com/translate_a/single"
BING_PAGE = "https://www.bing.com/translator"
BING_API = "https://www.bing.com/ttranslatev3?isVertical=1&IG={ig}&IID={iid}"
USER_AGENT = ("Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 "
              "(KHTML, like Gecko) Chrome/120.0.0.0 Safari/537.36")
GLYPH_RE = re.compile("[\ue000-\ue0ff]")
TOKEN_RE = re.compile(r"\{\s*G(\d+)\s*\}")

# Traducoes manuais curtas para textos de UI que o tradutor automatico deixa
# longos demais para o slot original (PT-BR <= EN). A chave e o texto mascarado
# devolvido por split_edges() (sem U+200B e sem espacos nas pontas). O valor pode
# usar {G0}..{G255} para os glifos da area privada, como no cache.
PT_MANUAIS = {
    # Menu principal e dialogos de save (aparecem no boot e na tela de titulo)
    "New Story": "Novo Jogo",
    "Chapter Select": "Capítulos",
    "Downloadable Content": "Conteúdo para Baixar",
    "Cancel load": "Cancelar",
    "Unable to load DTR: Retribution game save.": "Não foi possível carregar o save do jogo.",
    "Checking for downloadable content. Please wait.": "Verificando conteúdo. Aguarde.",
    "Load successful.": "Jogo carregado.",
    "No saved games present.": "Nenhum save encontrado.",
    "Save cancelled.": "Save cancelado.",
    "Unable to save DTR: Retribution game save.": "Não foi possível salvar o save do jogo.",
    "Loading DTR: Retribution game save. Please wait.": "Carregando o save do jogo. Aguarde.",
    "DTR: Retribution game saved.": "Jogo DTR: Retribution salvo.",
    "Create DTR: Retribution game save?": "Criar save de DTR: Retribution?",
    "Checking hard disk. Please wait.": "Verificando disco. Aguarde.",
    # Menus e botoes comuns
    "Camera Options": "Câmera",
    "Gameplay Options": "Opções de Jogo",
    "New gallery items have been unlocked in the Extras menu.": "Novos itens na galeria Extras.",
    "Trial Mode Enabled": "Modo Demo Ativado",
    "Resetting Menu System": "Reiniciando Menu",
    "Start Game": "Começar",
    "Start Demo": "Ver Demo",
    "Important": "Atenção",
    "Evidence locker": "Sala de Provas",
    "Case files": "Casos",
    "Start / Stop Playback": "Iniciar / Parar",
    "Access downloadable content": "Acessar DLC",
    "Disables Leaderboard ranking.": "Desativa ranking.",
    "Available only on completed levels.": "Só em fases concluídas.",
    "Some downloadable content is corrupt and cannot be used.": "Alguns conteúdos estão corrompidos.",
    "Downloadable content that is being used is missing and will be disabled.":
        "Conteúdo usado está ausente e será desativado.",
    "Downloadable content that is being used will be disabled as you have not yet completed this level.":
        "Conteúdo será desativado: fase não concluída.",
    "Continue": "Seguir",
    "Controls": "Comandos",
    "Settings": "Ajustes",
    "Main Menu": "Menu",
    "New Game": "Jogar",
    "Exit Game": "Sair",
    "Exit": "Sair",
    "Pause": "Pausa",
    "Paused": "Pausa",
    "Resume": "Seguir",
    "Restart": "Resetar",
    "Page 4": "Pág. 4",
    "Page 5": "Pág. 5",
    "Gun empty": "Sem balas",
    "Headshots": "Na cabeça",
    "Fire Rate": "Cadência",
    "My Score": "Pontos",
}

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


def _align16(n: int) -> int:
    return (n + XEN_ALIGN - 1) & ~(XEN_ALIGN - 1)


def rebuild_xen(raw: bytes, parsed: dict, new_blob: bytes) -> bytes:
    """Recompacta o stream 1 e realinha o padding a 16 bytes.

    Todos os .xen originais tem o inicio do stream 2 em align16(0x190 + comp1) e o
    fim do arquivo em align16(fim do ultimo stream), com zeros no padding. O loader
    depende desse alinhamento; preservar o padding antigo quando comp1 muda desloca
    o stream 2 e quebra a leitura. O stream 2 e preservado byte a byte (os bytes
    comprimidos originais sao copiados sem recompressao).
    """
    uncomp1 = struct.unpack_from(">I", raw, OFF_UNCOMP1)[0]
    if len(new_blob) != uncomp1:
        raise XenError(f"stream 1 mudou de tamanho ({len(new_blob)} != {uncomp1})")
    comp1 = zlib.compress(new_blob, 9)
    header = bytearray(parsed["header"])
    struct.pack_into(">I", header, OFF_COMP1, len(comp1))
    out = bytearray(header)
    out += comp1
    out += b"\x00" * (_align16(len(out)) - len(out))
    if len(parsed["streams"]) > 1:
        s2 = parsed["streams"][1]
        out += raw[s2["off"]:s2["off"] + s2["comp_len"]]
        out += b"\x00" * (_align16(len(out)) - len(out))
    # Sem stream 2 a cauda original e apenas o padding de zeros ate o proximo
    # multiplo de 16; o novo padding ja foi acrescentado acima.
    if len(out) % XEN_ALIGN != 0:
        raise XenError("arquivo reconstruido nao ficou alinhado a 16 bytes")
    out = bytes(out)
    # sanity check: o arquivo reconstruido precisa ser lido de volta
    check = parse_xen(out)
    if len(check["streams"]) != len(parsed["streams"]):
        raise XenError("reconstrucao alterou a quantidade de streams")
    if check["streams"][0]["blob"] != new_blob:
        raise XenError("roundtrip do stream 1 divergiu")
    for old_s, new_s in zip(parsed["streams"][1:], check["streams"][1:]):
        if old_s["blob"] != new_s["blob"]:
            raise XenError("roundtrip do stream 2 divergiu")
        if raw[old_s["off"]:old_s["off"] + old_s["comp_len"]] != \
                out[new_s["off"]:new_s["off"] + new_s["comp_len"]]:
            raise XenError("stream 2 comprimido nao foi preservado byte a byte")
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
        pt_raw = PT_MANUAIS.get(key)
        if pt_raw is None:
            entry = cache.get(key)
            if not isinstance(entry, dict) or not isinstance(entry.get("pt"), str) or not entry["pt"]:
                verdicts[src] = ("sem_traducao", None)
                stats["sem_traducao"] += 1
                continue
            pt_raw = entry["pt"]
        src_glyphs = [ord(ch) - 0xE000 for ch in src if 0xE000 <= ord(ch) <= 0xE0FF]
        body, err = decode_translation(pt_raw, src_glyphs)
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
            verdicts[src] = ("nao_cabe", final)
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


def _post_translate(params: list, timeout: float):
    data = urllib.parse.urlencode(params).encode("utf-8")
    req = urllib.request.Request(API_URL, data=data, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8"))


def fetch_translation(text: str, timeout: float) -> str:
    payload = _post_translate(
        [("client", "gtx"), ("sl", "en"), ("tl", "pt-BR"), ("dt", "t"), ("q", text)], timeout)
    out = "".join(seg[0] for seg in payload[0] if seg and seg[0])
    if not out.strip():
        raise ValueError("resposta vazia do tradutor")
    return out


def build_batch_query(texts: list) -> str:
    return "".join('<a i="%d">%s</a>' % (i, html.escape(t, quote=False))
                   for i, t in enumerate(texts))


def parse_batch_html(full: str, count: int) -> list:
    """Extrai as `count` traducoes de uma resposta HTML com marcadores <a i="N">.</a>."""
    pairs = re.findall(r'<a i="(\d+)">(.*?)</a>', full, flags=re.S)
    leftover = re.sub(r'<a i="\d+">.*?</a>', "", full, flags=re.S).strip()
    if leftover or len(pairs) != count:
        raise ValueError("lote html fora do formato esperado")
    out = {}
    for idx_s, content in pairs:
        idx = int(idx_s)
        if idx in out or not 0 <= idx < count:
            raise ValueError("lote html com indices duplicados/fora do range")
        out[idx] = html.unescape(content)
    return [out[i] for i in range(count)]


def fetch_batch(texts: list, timeout: float) -> list:
    """Traduz varias strings numa requisicao usando marcadores HTML <a i="N">...</a>."""
    payload = _post_translate(
        [("client", "gtx"), ("sl", "en"), ("tl", "pt-BR"), ("dt", "t"),
         ("format", "html"), ("q", build_batch_query(texts))], timeout)
    full = "".join(seg[0] for seg in payload[0] if seg and seg[0])
    return parse_batch_html(full, len(texts))


class BingSessionError(Exception):
    """Sessao/token do Bing expirou ou a pagina mudou; a sessao e renovada."""


class BingBackend:
    """Backend alternativo via endpoint publico do Bing Translator (ttranslatev3).

    Usado como fallback quando o Google Translate bloqueia (HTTP 429). Traduz para
    'pt' (portugues) em vez de 'pt-BR'; cada thread mantem a propria sessao
    (cookies + token da pagina /translator), renovada a cada 30 min ou quando o
    Bing responde com statusCode de erro.
    """

    name = "bing"

    def __init__(self, page_url: str = BING_PAGE):
        self.page_url = page_url
        self._local = threading.local()

    def _session(self, timeout: float) -> dict:
        sess = getattr(self._local, "sess", None)
        if sess is not None and time.time() - sess["ts"] < 1800:
            return sess
        cj = http.cookiejar.CookieJar()
        opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cj))
        opener.addheaders = [("User-Agent", USER_AGENT),
                             ("Accept-Language", "en-US,en;q=0.9")]
        page = opener.open(self.page_url, timeout=timeout).read().decode("utf-8", "replace")
        m_ig = re.search(r'IG:"([^"]+)"', page)
        m_iid = re.search(r'data-iid="(translator\.\d+)"', page)
        m_ap = re.search(r'params_AbusePreventionHelper\s*=\s*\[(\d+),"([^"]+)",(\d+)\]', page)
        if not (m_ig and m_iid and m_ap):
            raise BingSessionError("pagina do Bing sem os parametros esperados")
        sess = {"opener": opener, "ig": m_ig.group(1), "iid": m_iid.group(1),
                "key": m_ap.group(1), "token": m_ap.group(2), "ts": time.time()}
        self._local.sess = sess
        return sess

    def _request(self, text: str, timeout: float) -> str:
        sess = self._session(timeout)
        url = BING_API.format(ig=urllib.parse.quote(sess["ig"], safe=""),
                              iid=urllib.parse.quote(sess["iid"], safe=""))
        data = urllib.parse.urlencode([
            ("fromLang", "en"), ("to", "pt"),
            ("tryFetchingGenderDebiasedTranslations", "true"),
            ("text", text), ("token", sess["token"]), ("key", sess["key"]),
        ]).encode("utf-8")
        req = urllib.request.Request(url, data=data, headers={
            "Content-Type": "application/x-www-form-urlencoded",
            "Referer": self.page_url, "Origin": "https://www.bing.com",
            "User-Agent": USER_AGENT})
        try:
            with sess["opener"].open(req, timeout=timeout) as resp:
                payload = json.loads(resp.read().decode("utf-8"))
        except urllib.error.HTTPError as exc:
            if exc.code in (400, 401, 403):
                self._local.sess = None
                raise BingSessionError(f"bing HTTP {exc.code}") from exc
            raise
        if not isinstance(payload, list) or not payload:
            code = payload.get("statusCode") if isinstance(payload, dict) else None
            if code == 400:
                # texto grande demais (>1000 caracteres) ou invalido: nao adianta trocar sessao
                raise ValueError("bing statusCode 400")
            self._local.sess = None
            raise BingSessionError(f"bing statusCode {code}")
        try:
            out = payload[0]["translations"][0]["text"]
        except (KeyError, IndexError, TypeError) as exc:
            raise ValueError("resposta do Bing fora do formato") from exc
        if not isinstance(out, str) or not out.strip():
            raise ValueError("resposta vazia do tradutor")
        return out

    def fetch_single(self, text: str, timeout: float) -> str:
        return self._request(text, timeout)

    def fetch_batch(self, texts: list, timeout: float) -> list:
        # cada item vira uma linha marcada; o Bing preserva <a i="N">...</a> e as quebras
        q = "\n".join('<a i="%d">%s</a>' % (i, html.escape(t, quote=False))
                      for i, t in enumerate(texts))
        out = self._request(q, timeout)
        return parse_batch_html(out, len(texts))


class GoogleBackend:
    name = "google"

    def fetch_single(self, text: str, timeout: float) -> str:
        return fetch_translation(text, timeout)

    def fetch_batch(self, texts: list, timeout: float) -> list:
        return fetch_batch(texts, timeout)


def make_backend(name: str):
    return BingBackend() if name == "bing" else GoogleBackend()


BATCH_MAX_ITEMS = 25
# O Bing recusa (statusCode 400) o campo text com mais de 1000 caracteres; 850 da margem
# para tags, escapes HTML e quebras de linha. O Google tambem aceita lotes desse tamanho.
BATCH_MAX_CHARS = 850


def make_batches(keys: list) -> tuple:
    """Separa chaves em lotes HTML e em strings que precisam de requisicao individual
    (com quebra de linha ou muito longas). O custo de cada item e o tamanho real dele
    no lote (tag <a i="N"></a>, texto escapado e quebra de linha)."""
    batchable, singles = [], []
    for k in keys:
        if "\n" in k or "\r" in k or len(k) > 350:
            singles.append(k)
        else:
            batchable.append(k)
    batches, cur, cur_len = [], [], 0

    def item_cost(k, idx):
        esc = html.escape(k, quote=False)
        return len('<a i="">') + len(str(idx)) + len(esc) + len("</a>") + 1

    for k in batchable:
        cost = item_cost(k, len(cur))
        if cur and (len(cur) >= BATCH_MAX_ITEMS or cur_len + cost > BATCH_MAX_CHARS):
            batches.append(cur)
            cur, cur_len = [], 0
            cost = item_cost(k, 0)
        cur.append(k)
        cur_len += cost
    if cur:
        batches.append(cur)
    return batches, singles


def translate_missing(keys: list, cache: dict, cache_path: str, workers: int,
                      timeout: float, retries: int, use_batch: bool = True,
                      backend: str = "google") -> dict:
    """Traduz as chaves ausentes do cache. Devolve estatisticas da rede."""
    result = {"pedidas": len(keys), "obtidas": 0, "falhas": 0, "abortadas": 0,
              "lotes": 0, "lotes_ok": 0, "rede_indisponivel": False}
    if not keys:
        return result
    bk = make_backend(backend)
    bk_single, bk_batch = bk.fetch_single, bk.fetch_batch
    abort_after = 2 if backend == "google" else max(6, workers * 2)
    lock = threading.Lock()
    abort = threading.Event()
    state = {"streak": 0, "desde_save": 0}

    if use_batch:
        batches, singles = make_batches(keys)
    else:
        batches, singles = [], list(keys)
    tasks = [("batch", b) for b in batches] + [("single", k) for k in singles]
    result["lotes"] = len(batches)

    def call(fn, payload, is_batch: bool):
        """Chama fn(payload, timeout) com retentativas. Devolve (valor, erro)."""
        delay = 1.5
        last_err = ""
        for _ in range(retries + 1):
            if abort.is_set():
                return None, "abortado"
            try:
                val = fn(payload, timeout)
                with lock:
                    state["streak"] = 0
                return val, None
            except urllib.error.HTTPError as exc:
                last_err = f"HTTP {exc.code}"
                if exc.code == 429:
                    with lock:
                        state["streak"] += 1
                        blocked = state["streak"] >= abort_after
                        if blocked:
                            abort.set()
                    if blocked:
                        return None, last_err
                    retry_after = exc.headers.get("Retry-After") if exc.headers else None
                    wait = float(retry_after) if retry_after and retry_after.isdigit() else delay
                    time.sleep(min(wait, 30.0))
                elif 500 <= exc.code < 600:
                    time.sleep(delay)
                else:
                    return None, last_err
            except ValueError as exc:
                if is_batch:
                    return None, "parse"
                last_err = str(exc)
                return None, last_err
            except Exception as exc:  # timeout, DNS, JSON invalido...
                last_err = type(exc).__name__
                time.sleep(delay)
            delay = min(delay * 2.0, 20.0)
        return None, last_err

    def do_single(key: str):
        val, err = call(bk_single, key, False)
        if val is not None and val.strip():
            return key, val, None
        return key, None, err or "vazio"

    def do_batch(items: list, depth: int = 0):
        if abort.is_set():
            return [(k, None, "abortado") for k in items]
        vals, err = call(bk_batch, items, True)
        if vals is not None:
            out = []
            for k, v in zip(items, vals):
                if v and v.strip():
                    out.append((k, v, None))
                else:
                    out.append((k, None, "vazio"))
            return out
        if err == "abortado" or abort.is_set() or err != "parse":
            return [(k, None, err) for k in items]
        # formato inesperado: divide o lote; em ultimo caso, requisicoes individuais
        if len(items) > 1 and depth < 2:
            mid = len(items) // 2
            return do_batch(items[:mid], depth + 1) + do_batch(items[mid:], depth + 1)
        return [do_single(k) for k in items]

    def run_task(task):
        kind, payload = task
        if kind == "batch":
            return do_batch(payload)
        return [do_single(payload)]

    t0 = time.time()
    done_tasks = 0
    total_tasks = len(tasks)
    with concurrent.futures.ThreadPoolExecutor(max_workers=max(1, workers)) as pool:
        futures = [pool.submit(run_task, task) for task in tasks]
        for fut in concurrent.futures.as_completed(futures):
            items = fut.result()
            done_tasks += 1
            with lock:
                any_ok = False
                for key, pt, err in items:
                    if pt is not None:
                        cache[key] = {"pt": pt}
                        result["obtidas"] += 1
                        any_ok = True
                    elif err == "abortado":
                        result["abortadas"] += 1
                    else:
                        result["falhas"] += 1
                if any_ok:
                    result["lotes_ok"] += 1
                state["desde_save"] += sum(1 for _, pt, _ in items if pt is not None)
                if state["desde_save"] >= 25:
                    save_cache(cache_path, cache)
                    state["desde_save"] = 0
            if done_tasks % 5 == 0 or done_tasks == total_tasks or total_tasks <= 10:
                print(f"  traducao: {done_tasks}/{total_tasks} tarefas | obtidas={result['obtidas']} "
                      f"falhas={result['falhas']} abortadas={result['abortadas']} "
                      f"({time.time() - t0:.1f}s)", flush=True)
    save_cache(cache_path, cache)
    result["rede_indisponivel"] = abort.is_set()
    return result


# ---------------------------------------------------------------------------------------------
# Aplicacao in-place e gravacao do overlay
# ---------------------------------------------------------------------------------------------


def select_repack(recs: list, verdicts: dict, budget: int) -> dict:
    """Escolhe, por tabela, as traducoes que entram no pool repactado.

    O orcamento e a soma dos espacos livres da tabela (gaps). Traducoes que encolhem
    (delta <= 0) entram sempre e liberam espaco; as que crescem (delta > 0) sao
    escolhidas por menor delta (mais ocorrencias primeiro no empate) ate o limite.
    """
    groups = {}
    for r in recs:
        if r["len"] == 0:
            continue
        src = r["text"]
        if src in groups:
            info = groups[src]
            if info is not None:
                groups[src] = (info[0], info[1], info[2] + 1)
            continue
        verdict, text = verdicts.get(src, ("sem_traducao", None))
        if text is None:
            groups[src] = None
            continue
        delta = utf16_len(text) - utf16_len(src)
        if delta > 0 and verdict != "nao_cabe":
            groups[src] = None
        else:
            groups[src] = (text, delta, 1)
    chosen = {}
    credit = 0
    for src, info in groups.items():
        if info is None:
            continue
        text, delta, occ = info
        if delta <= 0:
            chosen[src] = text
            credit += -delta * occ
    cap = budget + credit
    spent = 0
    positives = []
    for src, info in groups.items():
        if info is None:
            continue
        text, delta, occ = info
        if delta > 0:
            positives.append((delta, -occ, src, text))
    positives.sort()
    for delta, neg_occ, src, text in positives:
        cost = delta * (-neg_occ)
        if spent + cost <= cap:
            spent += cost
            chosen[src] = text
    return chosen


def apply_to_file(name: str, raw: bytes, verdicts: dict, stats: Counter,
                  repack: bool = False) -> tuple:
    """Aplica as traducoes no stream 1. Devolve (bytes_novos, ocorrencias_aplicadas, parsed).

    repack=False: in-place estrito (so strings que cabem no proprio slot).
    repack=True: experimental; repactua o pool de cada tabela dentro da mesma regiao
    (atualiza f0/f1 de todos os registros e reaproveita o NUL das strings vizinhas
    para os registros vazios). Nao validado em jogo.
    """
    parsed = parse_xen(raw)
    blob = bytearray(parsed["streams"][0]["blob"])
    tables = detect_tables(bytes(blob))
    applied = 0
    for table in tables:
        recs = table["records"]
        region_start = table["start"] + 24 * table["count"]
        nonempty = [r for r in recs if r["len"] > 0]
        if repack and nonempty:
            min_sp = min(r["sp"] for r in nonempty)
            last_end = max(r["end"] for r in nonempty)
            pack_start = max(region_start, min_sp)
            capacity = last_end - pack_start
            used = sum(r["end"] - r["sp"] for r in nonempty)
            budget = capacity - used
            if capacity > 0 and budget >= 0:
                chosen = select_repack(recs, verdicts, budget)
                layout = {}
                cursor = pack_start
                for r in nonempty:
                    text = chosen.get(r["text"], r["text"])
                    nlen = utf16_len(text)
                    layout[r["pos"]] = (cursor, nlen, text)
                    cursor += 2 * (nlen + 1)
                if cursor <= last_end:
                    cur_end = None
                    for r in recs:
                        if r["len"] > 0:
                            sp, nlen, text = layout[r["pos"]]
                            blob[sp:sp + 2 * (nlen + 1)] = text.encode("utf-16-be") + b"\x00\x00"
                            struct.pack_into(">I", blob, r["pos"], sp - table["base"])
                            struct.pack_into(">I", blob, r["pos"] + 4, nlen)
                            cur_end = sp + 2 * (nlen + 1)
                            if r["text"] in chosen:
                                applied += 1
                                stats["repack_traduzida"] += 1
                            else:
                                stats["repack_reposicionada"] += 1
                        else:
                            new_sp = (cur_end - 2) if cur_end is not None else table["base"]
                            struct.pack_into(">I", blob, r["pos"], new_sp - table["base"])
                            blob[new_sp:new_sp + 2] = b"\x00\x00"
                    if cursor < last_end:
                        blob[cursor:last_end] = b"\x00" * (last_end - cursor)
                    blob_now = bytes(blob)
                    for r in recs:
                        nr = read_record(blob_now, table["base"], r["pos"])
                        want = chosen.get(r["text"], r["text"]) if r["len"] > 0 else ""
                        if nr is None or nr["text"] != want:
                            raise XenError(f"repack: validacao falhou em {name} ({r['pos']:#x})")
                    stats["tabelas_repactadas"] += 1
                    continue
                stats["repack_sem_espaco"] += 1
        # in-place estrito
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
    ap.add_argument("--backend", choices=("google", "bing"), default="google",
                    help="servico de traducao: google (padrao) ou bing (fallback)")
    ap.add_argument("--workers", type=int, default=2, help="threads de traducao (padrao: 2)")
    ap.add_argument("--timeout", type=float, default=20.0, help="timeout HTTP (e timeout da pagina Bing) em segundos")
    ap.add_argument("--max-retries", type=int, default=3, help="tentativas por requisicao")
    ap.add_argument("--no-batch", action="store_true",
                    help="uma string por requisicao (sem lotes HTML; gasta mais requisicoes)")
    ap.add_argument("--offline", action="store_true", help="nao acessa a rede; usa so o cache")
    ap.add_argument("--repack", action="store_true",
                    help="experimental: repactua o pool de strings de cada tabela para aplicar "
                         "traducoes maiores que o slot original (nao validado em jogo)")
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
    net = {"pedidas": 0, "obtidas": 0, "falhas": 0, "abortadas": 0, "lotes": 0, "lotes_ok": 0,
           "rede_indisponivel": False}
    if missing and not args.offline:
        print(f"Traduzindo {len(missing)} strings (backend={args.backend}, "
              f"workers={max(1, args.workers)}, lotes={'nao' if args.no_batch else 'sim'})...",
              flush=True)
        net = translate_missing(missing, cache, cache_path, max(1, args.workers),
                                args.timeout, max(0, args.max_retries),
                                use_batch=not args.no_batch, backend=args.backend)
        if net["rede_indisponivel"]:
            print("AVISO: tradutor bloqueou as requisicoes (HTTP 429). "
                  "As strings ja traduzidas ficaram no cache; rode de novo mais tarde.")
    elif missing:
        print(f"Modo offline: {len(missing)} strings sem traducao no cache serao mantidas em ingles.")
    still_missing = [k for k in eligible_keys
                     if not (isinstance(cache.get(k), dict) and isinstance(cache[k].get("pt"), str))]
    print(f"Strings ainda sem traducao no cache: {len(still_missing)}")

    # 3) veredito por string unica (build_verdicts ja contabiliza as ignoradas)
    verdicts, vstats = build_verdicts(unique_order, cache)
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
            new_raw, applied, parsed = apply_to_file(name, info["raw"], verdicts, vstats,
                                                     repack=args.repack)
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
        "backend": None if args.offline else args.backend,
        "repack": bool(args.repack),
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
