#!/usr/bin/env python3
"""Editor visual e CLI para arquivos .mpr (Lang.mpr / Muun.mpr) e XML-XOR-32 (.bmd / .template) do MU Online S22.

Sem dependencias externas (somente biblioteca padrao Python 3 + Tkinter).
"""

from __future__ import annotations

import argparse
import io
import os
import re
import shutil
import struct
import sys
import time
import xml.etree.ElementTree as ET
import zipfile
import zlib
from dataclasses import dataclass
from pathlib import Path
from typing import Dict, List, Optional, Sequence, Tuple

# Chave XOR externa de 3 bytes dos arquivos .mpr (Lang.mpr / Muun.mpr)
MPR_XOR_KEY = bytes([0x20, 0x13, 0x77])

# Chave do trailer GenerateCheckSum2 (4 bytes LE no final do .mpr, main.exe 0x006B3ECF)
MPR_CHECKSUM_KEY = 0x12DC

# Chave XOR de 32 bytes de zSources/ClientDLL/ServerInfo.cpp / Language.cpp (g_btBMDKey)
BMD_XOR_KEY = bytes([
    0x3E, 0xE2, 0x99, 0x90, 0xB7, 0x2D, 0xD7, 0xB5,
    0xE8, 0x85, 0xE0, 0x07, 0x91, 0x93, 0x4E, 0x02,
    0x37, 0x9D, 0xB3, 0x39, 0x8F, 0x4A, 0xE1, 0x09,
    0x2D, 0x32, 0xA1, 0xB8, 0xCB, 0x9F, 0x12, 0xE1,
])

# Tabela CRC-32 PKWARE (mesma usada pelo ZipCrypto)
_CRC_TABLE: List[int] = []
for _n in range(256):
    _c = _n
    for _ in range(8):
        if _c & 1:
            _c = 0xEDB88320 ^ (_c >> 1)
        else:
            _c >>= 1
    _CRC_TABLE.append(_c)

# Regex identico ao de zSources/ClientDLL/Language.cpp (g_LanguageFormatArgs)
FORMAT_ARGS_RE = re.compile(
    r"%%|%[-+#0]*(?:\*|[0-9]+)?(?:\.(?:\*|[0-9]+))?(?:hh|h|ll|l|j|z|t|L|I64|I32|I)?[diouxXeEfFgGaAcspn]"
)

FIXED_CHECK_SECTIONS = {
    "GameWindow",
    "InGameGeneral",
    "CommandWindow",
    "AddStats",
    "RankingPanel",
    "AntiLag",
    "Reconnect",
    "Camera3D",
    "ExpToolTip",
    "BuffToolTip",
    "ItemBank",
    "DailyReward",
}


# ---------------------------------------------------------------------------
# Utilitarios XOR / BMD / Descoberta de caminhos
# ---------------------------------------------------------------------------

def xor_mpr(data: bytes) -> bytes:
    """Aplica o XOR ciclico de 3 bytes (0x20, 0x13, 0x77) do formato .mpr."""
    k0, k1, k2 = MPR_XOR_KEY
    out = bytearray(data)
    ln = len(out)
    for i in range(0, ln, 3):
        out[i] ^= k0
    for i in range(1, ln, 3):
        out[i] ^= k1
    for i in range(2, ln, 3):
        out[i] ^= k2
    return bytes(out)


def generate_mpr_checksum(data: bytes, key: int = MPR_CHECKSUM_KEY) -> int:
    """Calcula o trailer de 4 bytes exigido pelo main.exe (GenerateCheckSum2 0x006B3ECF, key=0x12DC)."""
    dw_key = key & 0xFFFF
    dw_result = (dw_key << 9) & 0xFFFFFFFF
    limit = len(data) - 4
    i = 0
    while i <= limit:
        val = struct.unpack_from("<I", data, i)[0]
        if (((i >> 2) + dw_key) % 2) == 0:
            dw_result = (dw_result ^ val) & 0xFFFFFFFF
        else:
            dw_result = (dw_result + val) & 0xFFFFFFFF
        if (i % 16) == 0:
            shift = ((i >> 2) % 8) + 1
            dw_result = (dw_result ^ (((dw_key + dw_result) & 0xFFFFFFFF) >> shift)) & 0xFFFFFFFF
        i += 4
    return dw_result


def xor_bmd(data: bytes) -> bytes:
    """Aplica o XOR ciclico de 32 bytes de CustomText.bmd / Lang.template / ServerInfo.bmd."""
    key = BMD_XOR_KEY
    return bytes(b ^ key[i & 0x1F] for i, b in enumerate(data))


def repo_root() -> Path:
    return Path(__file__).resolve().parent.parent.parent


def find_default_mpr() -> Optional[Path]:
    for cand in (
        repo_root() / "MuClient" / "Data" / "Lang.mpr",
        Path.cwd() / "MuClient" / "Data" / "Lang.mpr",
        Path.cwd() / "Data" / "Lang.mpr",
        Path.cwd() / "Lang.mpr",
    ):
        if cand.is_file():
            return cand
    return None


def find_default_serverinfo(near: Optional[Path] = None) -> Optional[Path]:
    cands: List[Path] = []
    if near is not None:
        base = near.parent
        cands.extend([
            base / "Local" / "ServerInfo.bmd",
            base / "ServerInfo.bmd",
            base.parent / "Data" / "Local" / "ServerInfo.bmd",
        ])
    cands.extend([
        repo_root() / "MuClient" / "Data" / "Local" / "ServerInfo.bmd",
        Path.cwd() / "MuClient" / "Data" / "Local" / "ServerInfo.bmd",
        Path.cwd() / "Data" / "Local" / "ServerInfo.bmd",
    ])
    for cand in cands:
        if cand.is_file():
            return cand
    return None


def load_lang_mpr_password(serverinfo_path: Optional[Path] = None) -> Optional[str]:
    """Le LangMPRPassword de ServerInfo.bmd (XML-XOR-32) sem expor em logs."""
    target = serverinfo_path or find_default_serverinfo()
    if target is None or not target.is_file():
        return None
    raw = target.read_bytes()
    dec = xor_bmd(raw).decode("utf-8", errors="ignore")
    m = re.search(r'LangMPRPassword\s*=\s*"([^"]*)"', dec)
    return m.group(1) if m else None


def normalize_entry_name(name: str) -> str:
    """Normaliza nome interno no padrao .mpr (barras '/' com '/' inicial)."""
    s = name.replace("\\", "/").strip()
    while s.startswith("./"):
        s = s[2:]
    s = re.sub(r"/+", "/", s)
    if not s.startswith("/"):
        s = "/" + s
    return s


# ---------------------------------------------------------------------------
# ZipCrypto (PKWARE Traditional Encryption) em Python puro
# ---------------------------------------------------------------------------

class _ZipCrypter:
    """Cifragem PKWARE tradicional (compativel com zipfile.ZipFile e main.exe)."""

    def __init__(self, password: bytes) -> None:
        self.k0 = 0x12345678
        self.k1 = 0x23456789
        self.k2 = 0x34567890
        for b in password:
            self._update_keys(b)

    def _update_keys(self, c: int) -> None:
        self.k0 = (_CRC_TABLE[(self.k0 ^ c) & 0xFF] ^ (self.k0 >> 8)) & 0xFFFFFFFF
        self.k1 = ((self.k1 + (self.k0 & 0xFF)) * 134775813 + 1) & 0xFFFFFFFF
        self.k2 = (_CRC_TABLE[(self.k2 ^ ((self.k1 >> 24) & 0xFF)) & 0xFF] ^ (self.k2 >> 8)) & 0xFFFFFFFF

    def _decrypt_byte(self) -> int:
        temp = (self.k2 | 2) & 0xFFFF
        return ((temp * (temp ^ 1)) >> 8) & 0xFF

    def encrypt(self, data: bytes) -> bytes:
        out = bytearray(len(data))
        for i, c in enumerate(data):
            k = self._decrypt_byte()
            self._update_keys(c)
            out[i] = c ^ k
        return bytes(out)


def _dos_datetime(ts: Optional[Tuple[int, int, int, int, int, int]] = None) -> Tuple[int, int]:
    if ts is None:
        lt = time.localtime()
        ts = (lt.tm_year, lt.tm_mon, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec)
    year, month, day, hour, minute, second = ts
    if year < 1980:
        year = 1980
    dos_time = ((hour & 0x1F) << 11) | ((minute & 0x3F) << 5) | ((second // 2) & 0x1F)
    dos_date = (((year - 1980) & 0x7F) << 9) | ((month & 0x0F) << 5) | (day & 0x1F)
    return dos_time, dos_date


def build_encrypted_zip(
    entries: Sequence[Tuple[str, bytes, Optional[Tuple[int, int, int, int, int, int]]]],
    password: str,
    compress_level: int = 6,
) -> bytes:
    """Empacota [(nome, bytes_planos, date_time), ...] em um ZIP Deflate cifrado com ZipCrypto."""
    pwd_bytes = password.encode("utf-8") if password else b""
    use_enc = len(pwd_bytes) > 0
    buf = io.BytesIO()
    central_records: List[bytes] = []

    for idx, (raw_name, payload, dt) in enumerate(entries):
        name = normalize_entry_name(raw_name)
        zip_name = name.replace("/", "\\")
        name_bytes = zip_name.encode("utf-8")
        crc = zlib.crc32(payload) & 0xFFFFFFFF
        comp = zlib.compressobj(compress_level, zlib.DEFLATED, -zlib.MAX_WBITS)
        compressed = comp.compress(payload) + comp.flush()

        flag_bits = 0x0001 if use_enc else 0x0000
        # Bit UTF-8 se houver caractere fora de ASCII
        try:
            name_bytes.decode("ascii")
        except UnicodeDecodeError:
            flag_bits |= 0x0800

        if use_enc:
            # Header deterministico de 12 bytes (ultimo byte = MSB do CRC-32)
            # Evita depender de fontes externas e permite reprodutibilidade por entrada
            seed = zlib.crc32(f"{name}:{len(payload)}:{crc}:{idx}".encode("utf-8")) & 0xFFFFFFFF
            rand_hdr = bytearray(struct.pack("<IIH", seed, crc ^ 0xA5A55A5A, (idx * 7919) & 0xFFFF))
            # 11o byte + 12o byte (check byte do CRC-32)
            rand_hdr.append((seed >> 8) & 0xFF)
            rand_hdr.append((crc >> 24) & 0xFF)
            crypter = _ZipCrypter(pwd_bytes)
            enc_data = crypter.encrypt(bytes(rand_hdr) + compressed)
        else:
            enc_data = compressed

        dos_time, dos_date = _dos_datetime(dt)
        local_offset = buf.tell()

        # Local File Header (30 bytes)
        lfh = struct.pack(
            "<4sHHHHHIIIHH",
            b"PK\x03\x04",
            20,                 # version needed to extract (2.0)
            flag_bits,
            8,                  # Deflate
            dos_time,
            dos_date,
            crc,
            len(enc_data),
            len(payload),
            len(name_bytes),
            0,                  # extra len
        )
        buf.write(lfh)
        buf.write(name_bytes)
        buf.write(enc_data)

        # Central Directory Header (46 bytes)
        cdh = struct.pack(
            "<4sHHHHHHIIIHHHHHII",
            b"PK\x01\x02",
            30,                 # version made by (3.0)
            20,                 # version needed
            flag_bits,
            8,                  # Deflate
            dos_time,
            dos_date,
            crc,
            len(enc_data),
            len(payload),
            len(name_bytes),
            0,                  # extra len
            0,                  # comment len
            0,                  # disk number start
            0,                  # internal attrs
            0x20,               # external attrs (archive)
            local_offset,
        )
        central_records.append(cdh + name_bytes)

    cd_offset = buf.tell()
    for rec in central_records:
        buf.write(rec)
    cd_size = buf.tell() - cd_offset

    # End of Central Directory Record (22 bytes)
    eocd = struct.pack(
        "<4sHHHHIIH",
        b"PK\x05\x06",
        0,
        0,
        len(central_records),
        len(central_records),
        cd_size,
        cd_offset,
        0,
    )
    buf.write(eocd)
    return buf.getvalue()


# ---------------------------------------------------------------------------
# Classe de alto nivel para manipular arquivos .mpr
# ---------------------------------------------------------------------------

@dataclass
class MprEntry:
    name: str
    data: bytes
    date_time: Tuple[int, int, int, int, int, int] = (2026, 1, 1, 0, 0, 0)
    modified: bool = False


class MprArchive:
    def __init__(self, path: Optional[Path] = None, password: Optional[str] = None) -> None:
        self.path: Optional[Path] = path
        self.password: str = password or ""
        self.entries: Dict[str, MprEntry] = {}
        self.encrypted: bool = True

    @classmethod
    def open(cls, path: Path, password: Optional[str] = None) -> "MprArchive":
        resolved_pwd = password
        if resolved_pwd is None:
            resolved_pwd = load_lang_mpr_password(find_default_serverinfo(path)) or ""

        raw = path.read_bytes()
        if len(raw) >= 4 and struct.unpack_from("<I", raw, len(raw) - 4)[0] == generate_mpr_checksum(raw[:-4]):
            raw_body = raw[:-4]
        else:
            raw_body = raw
        dec = xor_mpr(raw_body)
        zf = zipfile.ZipFile(io.BytesIO(dec), "r")

        archive = cls(path=path, password=resolved_pwd)
        pwd_bytes = resolved_pwd.encode("utf-8") if resolved_pwd else None
        has_enc = any((info.flag_bits & 0x1) != 0 for info in zf.infolist())
        archive.encrypted = has_enc

        for info in zf.infolist():
            if info.is_dir():
                continue
            try:
                content = zf.read(info.filename, pwd=pwd_bytes if (info.flag_bits & 0x1) else None)
            except RuntimeError as exc:
                raise ValueError(
                    f"Falha ao descriptografar '{info.filename}' (verifique LangMPRPassword): {exc}"
                ) from exc
            norm = normalize_entry_name(info.filename)
            archive.entries[norm] = MprEntry(
                name=norm,
                data=content,
                date_time=info.date_time,
                modified=False,
            )
        zf.close()
        return archive

    def names(self) -> List[str]:
        return sorted(self.entries.keys(), key=lambda s: s.lower())

    def get(self, name: str) -> MprEntry:
        norm = normalize_entry_name(name)
        if norm not in self.entries:
            raise KeyError(f"Entrada nao encontrada no .mpr: {norm}")
        return self.entries[norm]

    def put(self, name: str, data: bytes) -> str:
        norm = normalize_entry_name(name)
        lt = time.localtime()
        dt = (lt.tm_year, lt.tm_mon, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec)
        self.entries[norm] = MprEntry(name=norm, data=data, date_time=dt, modified=True)
        return norm

    def delete(self, name: str) -> bool:
        norm = normalize_entry_name(name)
        if norm in self.entries:
            del self.entries[norm]
            return True
        return False

    def save(self, out_path: Optional[Path] = None, backup: bool = True) -> Path:
        target = out_path or self.path
        if target is None:
            raise ValueError("Caminho de saida nao definido.")

        ordered = [
            (self.entries[k].name, self.entries[k].data, self.entries[k].date_time)
            for k in self.names()
        ]
        zip_bytes = build_encrypted_zip(ordered, self.password if self.encrypted else "")

        # Auto-verificacao obrigatoria (testzip + leitura com senha de todas as entradas)
        pwd_bytes = self.password.encode("utf-8") if (self.encrypted and self.password) else None
        with zipfile.ZipFile(io.BytesIO(zip_bytes), "r") as check_zf:
            if pwd_bytes:
                check_zf.setpassword(pwd_bytes)
            bad = check_zf.testzip()
            if bad is not None:
                raise RuntimeError(f"Auto-verificacao ZIP falhou em '{bad}'")
            for name, orig, _ in ordered:
                zip_name = name.replace("/", "\\")
                lookup_name = zip_name if zip_name in check_zf.NameToInfo else name
                read_back = check_zf.read(lookup_name, pwd=pwd_bytes)
                if read_back != orig:
                    raise RuntimeError(f"Auto-verificacao de bytes falhou em '{name}'")

        mpr_body = xor_mpr(zip_bytes)
        checksum = generate_mpr_checksum(mpr_body)
        mpr_bytes = mpr_body + struct.pack("<I", checksum)

        if struct.unpack_from("<I", mpr_bytes, len(mpr_bytes) - 4)[0] != generate_mpr_checksum(mpr_bytes[:-4]):
            raise RuntimeError("Auto-verificacao do trailer GenerateCheckSum2 (.mpr) falhou.")

        if backup and target.exists():
            bak = target.with_suffix(target.suffix + ".bak")
            shutil.copy2(target, bak)

        target.parent.mkdir(parents=True, exist_ok=True)
        tmp = target.with_suffix(target.suffix + ".tmp")
        tmp.write_bytes(mpr_bytes)
        tmp.replace(target)
        self.path = target
        for entry in self.entries.values():
            entry.modified = False
        return target


# ---------------------------------------------------------------------------
# Validacao XML-XOR-32 (CustomText.bmd vs Lang.template)
# ---------------------------------------------------------------------------

def extract_format_args(text: str) -> str:
    return "".join(m.group(0) for m in FORMAT_ARGS_RE.finditer(text) if m.group(0) != "%%")


def validate_custom_text(custom_bmd: Path, template_file: Path) -> List[str]:
    """Valida contagem/ordem dos placeholders printf de CustomText.bmd contra Lang.template."""
    ct_xml = xor_bmd(custom_bmd.read_bytes()).decode("utf-8", errors="replace")
    tpl_xml = xor_bmd(template_file.read_bytes()).decode("utf-8", errors="replace")
    ct_root = ET.fromstring(ct_xml)
    tpl_root = ET.fromstring(tpl_xml)

    tpl_map: Dict[Tuple[str, str], str] = {}
    for sec in tpl_root:
        if sec.tag not in FIXED_CHECK_SECTIONS:
            continue
        for msg in sec.findall("Msg"):
            mid = msg.attrib.get("ID", "")
            tpl_map[(sec.tag, mid)] = extract_format_args(msg.attrib.get("Text", ""))

    errors: List[str] = []
    for sec in ct_root:
        if sec.tag not in FIXED_CHECK_SECTIONS:
            continue
        for msg in sec.findall("Msg"):
            mid = msg.attrib.get("ID", "")
            if (sec.tag, mid) not in tpl_map:
                continue
            expected = tpl_map[(sec.tag, mid)]
            actual = extract_format_args(msg.attrib.get("Text", ""))
            if expected != actual:
                errors.append(
                    f"[{sec.tag} ID={mid}] esperado='{expected}' encontrado='{actual}'"
                )
    return errors


# ---------------------------------------------------------------------------
# Comparacao Lang.mpr vs MuServer/Data
# ---------------------------------------------------------------------------

def run_diff_server(mpr: MprArchive, server_data: Path) -> List[str]:
    lines: List[str] = []

    def _txt(entry: str) -> str:
        return mpr.get(entry).data.decode("utf-8", errors="replace") if normalize_entry_name(entry) in mpr.entries else ""

    # Skills
    mpr_sk = {
        int(p[0]): p[1].strip('"')
        for l in _txt("/Skill(kor).txt").splitlines()
        if (p := l.strip().split("\t")) and p[0].isdigit() and len(p) >= 2
    }
    srv_sk: Dict[int, str] = {}
    sk_xml = server_data / "Skills" / "SkillList.xml"
    if sk_xml.is_file():
        for el in ET.parse(sk_xml).iter("Skill"):
            if (i := el.attrib.get("Index", "")).isdigit():
                srv_sk[int(i)] = el.attrib.get("Name", "")
    only_mpr = sorted(set(mpr_sk) - set(srv_sk))
    only_srv = sorted(set(srv_sk) - set(mpr_sk))
    lines.append(f"Skills: Lang.mpr={len(mpr_sk)} | Server={len(srv_sk)} | só_MPR={len(only_mpr)} | só_Server={len(only_srv)}")

    # Buffs
    mpr_bf = {
        int(p[0]): p[4].strip('"')
        for l in _txt("/BuffEffect.txt").splitlines()
        if (p := l.strip().split("\t")) and p[0].isdigit() and len(p) >= 5
    }
    srv_bf: Dict[int, str] = {}
    bf_xml = server_data / "BuffEffectManager.xml"
    if bf_xml.is_file():
        for el in ET.parse(bf_xml).iter("Buff"):
            if (i := el.attrib.get("Index", "")).isdigit():
                srv_bf[int(i)] = el.attrib.get("Name", "")
    lines.append(f"Buffs: Lang.mpr={len(mpr_bf)} | Server={len(srv_bf)} | só_MPR={sorted(set(mpr_bf) - set(srv_bf))}")

    # Gates
    mpr_gt = {
        int(p[0])
        for l in _txt("/Gate.txt").splitlines()
        if (p := l.strip().split("\t")) and p[0].isdigit()
    }
    srv_gt: set[int] = set()
    gt_xml = server_data / "Warps" / "GateSettings.xml"
    if gt_xml.is_file():
        for el in ET.parse(gt_xml).iter("Gate"):
            if (i := el.attrib.get("Index", "")).isdigit():
                srv_gt.add(int(i))
    lines.append(f"Gates: Lang.mpr={len(mpr_gt)} | Server={len(srv_gt)} | só_MPR={sorted(mpr_gt - srv_gt)}")

    # MoveReq
    mpr_mv = {
        int(p[0]): p[1].strip('"')
        for l in _txt("/movereq(kor).txt").splitlines()
        if (p := l.strip().split("\t")) and p[0].isdigit() and len(p) >= 2
    }
    srv_mv: Dict[int, str] = {}
    mv_xml = server_data / "Warps" / "MoveReq.xml"
    if mv_xml.is_file():
        for el in ET.parse(mv_xml).iter("Warp"):
            if (i := el.attrib.get("Index", "")).isdigit():
                srv_mv[int(i)] = el.attrib.get("ServerName", "")
    only_mv = sorted(set(mpr_mv) - set(srv_mv))
    lines.append(f"MoveReq: Lang.mpr={len(mpr_mv)} | Server={len(srv_mv)} | só_MPR={[(k, mpr_mv[k]) for k in only_mv]}")

    # 4th Tree & S22 files
    pairs = [
        ("/4ThTreeData.txt", server_data / "Skills" / "SkillTreeData_4th.xml"),
        ("/ConfusionStoneMonsterSet.txt", server_data / "Skills" / "ConfusionStone.xml"),
        ("/ArtifactOption.txt", server_data / "Items" / "Artifacts" / "ArtifactOption.xml"),
        ("/ArtifactSystem.txt", server_data / "Items" / "Artifacts" / "ArtifactSystem.xml"),
        ("/ParticleBook.txt", server_data / "Items" / "AbilityTree5th" / "AbilityCardBook.xml"),
        ("/ParticleSkill.txt", server_data / "Items" / "AbilityTree5th" / "AbilityCardSkill.xml"),
        ("/EarringAttribute.txt", server_data / "Items" / "EarringAttribute.xml"),
        ("/WingAttribute.txt", server_data / "Items" / "Pentagrams" / "PentagramWingAttribute.xml"),
        ("/WingCoreOption.txt", server_data / "Items" / "WingCoreOption.xml"),
        ("/ErtelSetOption.txt", server_data / "Items" / "Pentagrams" / "ErrtelSetOption.xml"),
        ("/MUQuest.txt", server_data / "Quests" / "MuQuest.xml"),
        ("/GuideQuest.txt", server_data / "Quests" / "GuideQuest.xml"),
        ("/MUPassInfo.txt", server_data / "Events" / "SeasonPass.xml"),
        ("/HuntingRecord.txt", server_data / "HuntingRecord.xml"),
    ]
    for entry, xmlp in pairs:
        mpr_rows = sum(1 for l in _txt(entry).splitlines() if l.strip() and l.strip()[0].isdigit())
        srv_nodes = sum(1 for _ in ET.parse(xmlp).getroot().iter()) - 1 if xmlp.is_file() else -1
        lines.append(f"{entry:34s} MPR_rows={mpr_rows:5d} | {xmlp.name:30s} XML_elems={srv_nodes}")
    return lines


# ---------------------------------------------------------------------------
# Interface Grafica (Tkinter)
# ---------------------------------------------------------------------------

def launch_gui(initial_mpr: Optional[Path] = None) -> int:
    import tkinter as tk
    from tkinter import filedialog, messagebox, simpledialog, ttk

    root = tk.Tk()
    root.title("Lang.mpr & Client Text Editor (MU Online S22)")
    root.geometry("1120x740")
    root.minsize(900, 600)

    state: Dict[str, object] = {
        "archive": None,
        "selected_entry": None,
        "dirty": False,
        "bmd_path": None,
    }

    notebook = ttk.Notebook(root)
    notebook.pack(fill=tk.BOTH, expand=True, padx=6, pady=6)

    # ================= TAB 1: .mpr =================
    tab_mpr = ttk.Frame(notebook)
    notebook.add(tab_mpr, text="Arquivo .mpr (Lang.mpr / Muun.mpr)")

    top = ttk.Frame(tab_mpr, padding=6)
    top.pack(fill=tk.X)

    path_var = tk.StringVar(value=str(initial_mpr or find_default_mpr() or ""))
    pwd_var = tk.StringVar(value=load_lang_mpr_password(find_default_serverinfo(Path(path_var.get()) if path_var.get() else None)) or "")
    show_pwd = tk.BooleanVar(value=False)
    backup_var = tk.BooleanVar(value=True)
    enc_var = tk.StringVar(value="utf-8")
    filter_var = tk.StringVar()
    status_var = tk.StringVar(value="Pronto.")

    ttk.Label(top, text=".mpr:").grid(row=0, column=0, sticky=tk.W)
    ttk.Entry(top, textvariable=path_var, width=58).grid(row=0, column=1, padx=4, sticky=tk.EW)
    ttk.Button(top, text="Abrir...", command=lambda: _pick_open_mpr()).grid(row=0, column=2, padx=2)
    ttk.Button(top, text="Carregar", command=lambda: _load_mpr()).grid(row=0, column=3, padx=2)
    ttk.Button(top, text="Salvar .mpr", command=lambda: _save_mpr()).grid(row=0, column=4, padx=2)
    ttk.Checkbutton(top, text="Backup .bak", variable=backup_var).grid(row=0, column=5, padx=4)

    ttk.Label(top, text="Senha:").grid(row=1, column=0, sticky=tk.W, pady=(4, 0))
    pwd_entry = ttk.Entry(top, textvariable=pwd_var, width=32, show="*")
    pwd_entry.grid(row=1, column=1, sticky=tk.W, padx=4, pady=(4, 0))
    ttk.Checkbutton(
        top,
        text="Mostrar senha",
        variable=show_pwd,
        command=lambda: pwd_entry.configure(show="" if show_pwd.get() else "*"),
    ).grid(row=1, column=2, columnspan=2, sticky=tk.W, pady=(4, 0))
    ttk.Label(top, text="Encoding:").grid(row=1, column=4, sticky=tk.E, pady=(4, 0))
    ttk.Combobox(top, textvariable=enc_var, values=("utf-8", "cp1252", "cp949", "latin-1"), width=10, state="readonly").grid(row=1, column=5, sticky=tk.W, pady=(4, 0))
    top.columnconfigure(1, weight=1)

    # Botoes de acao
    bar = ttk.Frame(tab_mpr, padding=(6, 0, 6, 4))
    bar.pack(fill=tk.X)
    ttk.Label(bar, text="Filtro:").pack(side=tk.LEFT)
    filter_entry = ttk.Entry(bar, textvariable=filter_var, width=22)
    filter_entry.pack(side=tk.LEFT, padx=(4, 8))
    ttk.Button(bar, text="Buscar Texto...", command=lambda: _global_search()).pack(side=tk.LEFT, padx=2)
    ttk.Button(bar, text="Extrair Selecionado", command=lambda: _extract_one()).pack(side=tk.LEFT, padx=2)
    ttk.Button(bar, text="Extrair Tudo", command=lambda: _extract_all()).pack(side=tk.LEFT, padx=2)
    ttk.Button(bar, text="Adicionar/Substituir...", command=lambda: _add_file()).pack(side=tk.LEFT, padx=2)
    ttk.Button(bar, text="Deletar Selecionado", command=lambda: _delete_entry()).pack(side=tk.LEFT, padx=2)
    ttk.Button(bar, text="Aplicar Edição (em memória)", command=lambda: _apply_edit()).pack(side=tk.RIGHT, padx=2)

    paned = ttk.PanedWindow(tab_mpr, orient=tk.HORIZONTAL)
    paned.pack(fill=tk.BOTH, expand=True, padx=6, pady=4)

    left_f = ttk.Frame(paned)
    right_f = ttk.Frame(paned)
    paned.add(left_f, weight=1)
    paned.add(right_f, weight=3)

    listbox = tk.Listbox(left_f, exportselection=False, font=("Consolas", 9))
    lb_scroll = ttk.Scrollbar(left_f, orient=tk.VERTICAL, command=listbox.yview)
    listbox.configure(yscrollcommand=lb_scroll.set)
    listbox.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
    lb_scroll.pack(side=tk.RIGHT, fill=tk.Y)

    editor_header = ttk.Label(right_f, text="Selecione um arquivo interno à esquerda.")
    editor_header.pack(anchor=tk.W, pady=(0, 2))
    text_frame = ttk.Frame(right_f)
    text_frame.pack(fill=tk.BOTH, expand=True)
    editor = tk.Text(text_frame, wrap=tk.NONE, font=("Consolas", 9), undo=True)
    ed_y = ttk.Scrollbar(text_frame, orient=tk.VERTICAL, command=editor.yview)
    ed_x = ttk.Scrollbar(right_f, orient=tk.HORIZONTAL, command=editor.xview)
    editor.configure(yscrollcommand=ed_y.set, xscrollcommand=ed_x.set)
    editor.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
    ed_y.pack(side=tk.RIGHT, fill=tk.Y)
    ed_x.pack(fill=tk.X)

    ttk.Label(tab_mpr, textvariable=status_var, relief=tk.SUNKEN, anchor=tk.W).pack(fill=tk.X, side=tk.BOTTOM)

    def _refresh_list(*_args: object) -> None:
        listbox.delete(0, tk.END)
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        if not arc:
            return
        q = filter_var.get().strip().lower()
        shown = 0
        for name in arc.names():
            if q and q not in name.lower():
                continue
            mark = " *" if arc.entries[name].modified else ""
            listbox.insert(tk.END, f"{name}{mark}")
            shown += 1
        status_var.set(f"{shown}/{len(arc.entries)} arquivos listados" + (" (alterações não salvas)" if state["dirty"] else ""))

    filter_var.trace_add("write", _refresh_list)

    def _pick_open_mpr() -> None:
        fn = filedialog.askopenfilename(title="Abrir arquivo .mpr", filetypes=[("Arquivos MPR", "*.mpr"), ("Todos", "*.*")])
        if fn:
            path_var.set(fn)
            if not pwd_var.get():
                found = load_lang_mpr_password(find_default_serverinfo(Path(fn)))
                if found:
                    pwd_var.set(found)
            _load_mpr()

    def _load_mpr() -> None:
        p = Path(path_var.get().strip())
        if not p.is_file():
            messagebox.showerror("Erro", f"Arquivo não encontrado:\n{p}")
            return
        try:
            arc = MprArchive.open(p, pwd_var.get())
        except Exception as exc:
            messagebox.showerror("Erro ao abrir .mpr", str(exc))
            return
        state["archive"] = arc
        state["selected_entry"] = None
        state["dirty"] = False
        editor.delete("1.0", tk.END)
        editor_header.configure(text=f"Carregado: {p.name} ({len(arc.entries)} entradas)")
        _refresh_list()

    def _on_select(_evt: object = None) -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        sel = listbox.curselection()
        if not arc or not sel:
            return
        raw_lbl = listbox.get(sel[0])
        name = raw_lbl[:-2] if raw_lbl.endswith(" *") else raw_lbl
        entry = arc.get(name)
        state["selected_entry"] = name
        txt = entry.data.decode(enc_var.get(), errors="replace")
        editor.delete("1.0", tk.END)
        editor.insert("1.0", txt)
        editor_header.configure(text=f"{name}  |  {len(entry.data):,} bytes")

    listbox.bind("<<ListboxSelect>>", _on_select)

    def _apply_edit() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        name: Optional[str] = state["selected_entry"]  # type: ignore[assignment]
        if not arc or not name:
            return
        content = editor.get("1.0", "end-1c")
        # Preserva CRLF padrao do cliente
        content = content.replace("\r\n", "\n").replace("\n", "\r\n")
        arc.put(name, content.encode(enc_var.get(), errors="replace"))
        state["dirty"] = True
        _refresh_list()
        status_var.set(f"Edição aplicada em memória para {name}. Clique em 'Salvar .mpr' para gravar.")

    def _save_mpr() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        if not arc:
            return
        if state["selected_entry"]:
            _apply_edit()
        try:
            saved = arc.save(backup=backup_var.get())
            state["dirty"] = False
            _refresh_list()
            messagebox.showinfo("Salvo", f"Arquivo salvo e auto-verificado com sucesso:\n{saved}")
        except Exception as exc:
            messagebox.showerror("Erro ao salvar .mpr", str(exc))

    def _extract_one() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        name: Optional[str] = state["selected_entry"]  # type: ignore[assignment]
        if not arc or not name:
            return
        base = Path(name).name
        dest = filedialog.asksaveasfilename(title="Extrair arquivo", initialfile=base)
        if dest:
            Path(dest).write_bytes(arc.get(name).data)
            status_var.set(f"Extraído: {dest}")

    def _extract_all() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        if not arc:
            return
        out_dir = filedialog.askdirectory(title="Pasta de destino para extração")
        if not out_dir:
            return
        out = Path(out_dir)
        for name in arc.names():
            dest = out / name.lstrip("/")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(arc.entries[name].data)
        messagebox.showinfo("Concluído", f"{len(arc.entries)} arquivos extraídos para:\n{out}")

    def _add_file() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        if not arc:
            return
        src = filedialog.askopenfilename(title="Selecionar arquivo para adicionar/substituir")
        if not src:
            return
        default_name = "/" + Path(src).name
        target_name = simpledialog.askstring("Caminho interno no .mpr", "Ex.: /Text(kor).txt ou /Pasta/Arquivo.txt", initialvalue=default_name)
        if not target_name:
            return
        norm = arc.put(target_name, Path(src).read_bytes())
        state["dirty"] = True
        _refresh_list()
        status_var.set(f"Adicionado/substituído em memória: {norm}")

    def _delete_entry() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        name: Optional[str] = state["selected_entry"]  # type: ignore[assignment]
        if not arc or not name:
            return
        if not messagebox.askyesno("Confirmar exclusão", f"Remover '{name}' do pacote .mpr?"):
            return
        arc.delete(name)
        state["selected_entry"] = None
        state["dirty"] = True
        editor.delete("1.0", tk.END)
        editor_header.configure(text="Entrada removida (clique em 'Salvar .mpr' para gravar).")
        _refresh_list()

    def _global_search() -> None:
        arc: Optional[MprArchive] = state["archive"]  # type: ignore[assignment]
        if not arc:
            return
        query = simpledialog.askstring("Buscar em todo o .mpr", "Texto a procurar (case-insensitive):")
        if not query:
            return
        ql = query.lower()
        hits: List[str] = []
        for name in arc.names():
            txt = arc.entries[name].data.decode(enc_var.get(), errors="replace")
            for ln, line in enumerate(txt.splitlines(), 1):
                if ql in line.lower():
                    hits.append(f"{name}:{ln}: {line[:120]}")
                    if len(hits) >= 500:
                        break
            if len(hits) >= 500:
                break
        win = tk.Toplevel(root)
        win.title(f"Resultados para '{query}' ({len(hits)})")
        win.geometry("820x460")
        txt_w = tk.Text(win, font=("Consolas", 9))
        sc = ttk.Scrollbar(win, orient=tk.VERTICAL, command=txt_w.yview)
        txt_w.configure(yscrollcommand=sc.set)
        txt_w.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
        sc.pack(side=tk.RIGHT, fill=tk.Y)
        txt_w.insert("1.0", "\n".join(hits) if hits else "Nenhuma ocorrência encontrada.")
        txt_w.configure(state=tk.DISABLED)

    # ================= TAB 2: XML-XOR-32 =================
    tab_bmd = ttk.Frame(notebook)
    notebook.add(tab_bmd, text="XML-XOR-32 (CustomText.bmd / .template)")

    btop = ttk.Frame(tab_bmd, padding=6)
    btop.pack(fill=tk.X)
    bmd_var = tk.StringVar(value=str(repo_root() / "MuClient" / "Data" / "Local" / "CustomText.bmd"))
    tpl_var = tk.StringVar(value=str(repo_root() / "MuClient" / "Data" / "Local" / "Lang.template"))
    bstatus = tk.StringVar(value="Pronto.")

    ttk.Label(btop, text="Arquivo BMD:").grid(row=0, column=0, sticky=tk.W)
    ttk.Entry(btop, textvariable=bmd_var, width=60).grid(row=0, column=1, padx=4, sticky=tk.EW)
    ttk.Button(btop, text="Abrir...", command=lambda: _pick_bmd()).grid(row=0, column=2, padx=2)
    ttk.Button(btop, text="Decodificar", command=lambda: _load_bmd()).grid(row=0, column=3, padx=2)
    ttk.Button(btop, text="Salvar BMD", command=lambda: _save_bmd()).grid(row=0, column=4, padx=2)
    ttk.Label(btop, text="Lang.template:").grid(row=1, column=0, sticky=tk.W, pady=(4, 0))
    ttk.Entry(btop, textvariable=tpl_var, width=60).grid(row=1, column=1, padx=4, pady=(4, 0), sticky=tk.EW)
    ttk.Button(btop, text="Validar %d/%s", command=lambda: _validate_bmd()).grid(row=1, column=2, columnspan=3, sticky=tk.W, pady=(4, 0))
    btop.columnconfigure(1, weight=1)

    bedit_f = ttk.Frame(tab_bmd, padding=6)
    bedit_f.pack(fill=tk.BOTH, expand=True)
    beditor = tk.Text(bedit_f, wrap=tk.NONE, font=("Consolas", 9), undo=True)
    by = ttk.Scrollbar(bedit_f, orient=tk.VERTICAL, command=beditor.yview)
    bx = ttk.Scrollbar(tab_bmd, orient=tk.HORIZONTAL, command=beditor.xview)
    beditor.configure(yscrollcommand=by.set, xscrollcommand=bx.set)
    beditor.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)
    by.pack(side=tk.RIGHT, fill=tk.Y)
    bx.pack(fill=tk.X, padx=6)
    ttk.Label(tab_bmd, textvariable=bstatus, relief=tk.SUNKEN, anchor=tk.W).pack(fill=tk.X, side=tk.BOTTOM)

    def _pick_bmd() -> None:
        fn = filedialog.askopenfilename(title="Abrir XML-XOR-32", filetypes=[("BMD / Template", "*.bmd *.template"), ("Todos", "*.*")])
        if fn:
            bmd_var.set(fn)
            _load_bmd()

    def _load_bmd() -> None:
        p = Path(bmd_var.get().strip())
        if not p.is_file():
            messagebox.showerror("Erro", f"Arquivo não encontrado:\n{p}")
            return
        txt = xor_bmd(p.read_bytes()).decode("utf-8", errors="replace")
        beditor.delete("1.0", tk.END)
        beditor.insert("1.0", txt)
        state["bmd_path"] = p
        bstatus.set(f"Decodificado: {p} ({len(txt):,} chars)")

    def _save_bmd() -> None:
        p = Path(bmd_var.get().strip())
        content = beditor.get("1.0", "end-1c").replace("\r\n", "\n").replace("\n", "\r\n")
        try:
            ET.fromstring(content)
        except ET.ParseError as exc:
            if not messagebox.askyesno("XML inválido", f"Erro de sintaxe XML:\n{exc}\n\nDeseja salvar mesmo assim?"):
                return
        if backup_var.get() and p.exists():
            shutil.copy2(p, p.with_suffix(p.suffix + ".bak"))
        p.write_bytes(xor_bmd(content.encode("utf-8")))
        bstatus.set(f"Salvo (XML-XOR-32): {p}")
        messagebox.showinfo("Salvo", f"Arquivo salvo:\n{p}")

    def _validate_bmd() -> None:
        p = Path(bmd_var.get().strip())
        t = Path(tpl_var.get().strip())
        if not p.is_file() or not t.is_file():
            messagebox.showerror("Erro", "Informe caminhos válidos para CustomText.bmd e Lang.template.")
            return
        errs = validate_custom_text(p, t)
        if not errs:
            messagebox.showinfo("Validação OK", "Todos os argumentos printf (%d, %s, ...) conferem com Lang.template!")
        else:
            messagebox.showwarning("Erros encontrados", "\n".join(errs[:25]))

    if path_var.get() and Path(path_var.get()).is_file():
        _load_mpr()

    root.mainloop()
    return 0


# ---------------------------------------------------------------------------
# CLI
# ---------------------------------------------------------------------------

def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Editor/Extrator CLI e GUI para arquivos .mpr e XML-XOR-32 do MU Online S22.")
    p.add_argument("--password", help="Senha do ZIP interno (padrao: auto-detecta em ServerInfo.bmd).")
    p.add_argument("--serverinfo", type=Path, help="Caminho para ServerInfo.bmd (para auto-ler LangMPRPassword).")
    sub = p.add_subparsers(dest="cmd")

    g = sub.add_parser("gui", help="Abre a interface gráfica (padrão sem argumentos).")
    g.add_argument("mpr", nargs="?", type=Path)

    ls = sub.add_parser("list", help="Lista entradas internas de um arquivo .mpr.")
    ls.add_argument("mpr", type=Path)

    sr = sub.add_parser("search", help="Busca texto em todos os arquivos internos do .mpr.")
    sr.add_argument("mpr", type=Path)
    sr.add_argument("query")
    sr.add_argument("--regex", action="store_true")
    sr.add_argument("--encoding", default="utf-8")

    ex = sub.add_parser("extract", help="Extrai uma entrada ou todo o conteúdo do .mpr.")
    ex.add_argument("mpr", type=Path)
    ex.add_argument("out_dir", type=Path)
    ex.add_argument("--entry", help="Extrai somente esta entrada interna (ex.: /Text(kor).txt).")

    pt = sub.add_parser("put", help="Adiciona ou substitui um arquivo dentro do .mpr.")
    pt.add_argument("mpr", type=Path)
    pt.add_argument("entry_path")
    pt.add_argument("src_file", type=Path)
    pt.add_argument("--out", type=Path, help="Arquivo .mpr de saída (padrão: sobrescreve o original).")
    pt.add_argument("--no-backup", action="store_true")

    dl = sub.add_parser("delete", help="Remove uma ou mais entradas do .mpr.")
    dl.add_argument("mpr", type=Path)
    dl.add_argument("entries", nargs="+")
    dl.add_argument("--out", type=Path)
    dl.add_argument("--no-backup", action="store_true")

    rp = sub.add_parser("repack", help="Empacota uma pasta inteira em um arquivo .mpr.")
    rp.add_argument("src_dir", type=Path)
    rp.add_argument("out_mpr", type=Path)
    rp.add_argument("--no-encrypt", action="store_true")
    rp.add_argument("--no-backup", action="store_true")

    bd = sub.add_parser("bmd-decode", help="Decodifica um arquivo XML-XOR-32 (.bmd/.template) para XML.")
    bd.add_argument("src", type=Path)
    bd.add_argument("dst", type=Path)

    be = sub.add_parser("bmd-encode", help="Codifica um XML para XML-XOR-32 (.bmd/.template).")
    be.add_argument("src", type=Path)
    be.add_argument("dst", type=Path)

    bv = sub.add_parser("bmd-validate", help="Valida placeholders printf de CustomText.bmd contra Lang.template.")
    bv.add_argument("custom_bmd", type=Path)
    bv.add_argument("template_file", type=Path)

    df = sub.add_parser("diff-server", help="Compara tabelas do Lang.mpr com os XMLs de MuServer/Data.")
    df.add_argument("mpr", type=Path)
    df.add_argument("server_data", type=Path)
    return p


def _resolve_pwd(args: argparse.Namespace, mpr_path: Optional[Path] = None) -> str:
    if args.password is not None:
        return args.password
    si = args.serverinfo or find_default_serverinfo(mpr_path)
    return load_lang_mpr_password(si) or ""


def main(argv: Optional[Sequence[str]] = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)

    if args.cmd is None or args.cmd == "gui":
        return launch_gui(getattr(args, "mpr", None))

    if args.cmd == "list":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        for name in arc.names():
            print(f"{name:55s} {len(arc.entries[name].data):9d}")
        print(f"Total: {len(arc.entries)} entradas")
        return 0

    if args.cmd == "search":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        rx = re.compile(args.query, re.I) if args.regex else None
        ql = args.query.lower()
        hits = 0
        for name in arc.names():
            txt = arc.entries[name].data.decode(args.encoding, errors="replace")
            for ln, line in enumerate(txt.splitlines(), 1):
                if (rx.search(line) if rx else (ql in line.lower())):
                    print(f"{name}:{ln}: {line[:160]}")
                    hits += 1
        print(f"Total de ocorrencias: {hits}")
        return 0

    if args.cmd == "extract":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        args.out_dir.mkdir(parents=True, exist_ok=True)
        if args.entry:
            entry = arc.get(args.entry)
            dest = args.out_dir / entry.name.lstrip("/")
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(entry.data)
            print(f"Extraido: {dest} ({len(entry.data)} bytes)")
        else:
            for name in arc.names():
                dest = args.out_dir / name.lstrip("/")
                dest.parent.mkdir(parents=True, exist_ok=True)
                dest.write_bytes(arc.entries[name].data)
            print(f"Extraidas {len(arc.entries)} entradas para {args.out_dir}")
        return 0

    if args.cmd == "put":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        norm = arc.put(args.entry_path, args.src_file.read_bytes())
        saved = arc.save(out_path=args.out, backup=not args.no_backup)
        print(f"Atualizado {norm} e salvo em {saved} ({len(arc.entries)} entradas, auto-verificado)")
        return 0

    if args.cmd == "delete":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        removed = 0
        for item in args.entries:
            if arc.delete(item):
                print(f"Removido: {normalize_entry_name(item)}")
                removed += 1
            else:
                print(f"Nao encontrado: {normalize_entry_name(item)}")
        if removed == 0:
            return 1
        saved = arc.save(out_path=args.out, backup=not args.no_backup)
        print(f"Salvo {saved} ({len(arc.entries)} entradas restantes, auto-verificado)")
        return 0

    if args.cmd == "repack":
        arc = MprArchive(path=args.out_mpr, password="" if args.no_encrypt else _resolve_pwd(args, args.out_mpr))
        arc.encrypted = not args.no_encrypt
        count = 0
        for fp in sorted(args.src_dir.rglob("*")):
            if fp.is_file():
                rel = "/" + fp.relative_to(args.src_dir).as_posix()
                arc.put(rel, fp.read_bytes())
                count += 1
        saved = arc.save(out_path=args.out_mpr, backup=not args.no_backup)
        print(f"Empacotadas {count} entradas em {saved} (auto-verificado)")
        return 0

    if args.cmd == "bmd-decode":
        args.dst.parent.mkdir(parents=True, exist_ok=True)
        args.dst.write_bytes(xor_bmd(args.src.read_bytes()))
        print(f"Decodificado: {args.src} -> {args.dst}")
        return 0

    if args.cmd == "bmd-encode":
        args.dst.parent.mkdir(parents=True, exist_ok=True)
        args.dst.write_bytes(xor_bmd(args.src.read_bytes()))
        print(f"Codificado: {args.src} -> {args.dst}")
        return 0

    if args.cmd == "bmd-validate":
        errs = validate_custom_text(args.custom_bmd, args.template_file)
        if not errs:
            print("OK: todos os placeholders printf conferem com Lang.template")
            return 0
        for e in errs:
            print("ERRO:", e)
        return 1

    if args.cmd == "diff-server":
        arc = MprArchive.open(args.mpr, _resolve_pwd(args, args.mpr))
        for line in run_diff_server(arc, args.server_data):
            print(line)
        return 0

    return 1


if __name__ == "__main__":
    raise SystemExit(main())
