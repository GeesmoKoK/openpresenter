#!/usr/bin/env python3
"""Makes the synthetic ProPresenter 22 "Workspaces" folder beside this file. Nothing in it comes from a real workspace:
the shape follows docs/propresenter-22-workspaces.md of https://github.com/eugenius1/presenter-garage, the words are
John Newton's "Amazing Grace" (1779, public domain) or made up.

  cargo build --release --manifest-path third_party/lorojson/Cargo.toml --example snapshot --target-dir build/cargo
  tests/fixtures/pp22/make.py build/cargo/release/examples/snapshot
"""
import hashlib, json, pathlib, shutil, sqlite3, struct, subprocess, sys, tempfile, uuid, wave, zlib

OUT = pathlib.Path(__file__).parent / "Workspaces"
MAIN, YOUTH = "6f1d2c3b-0a4e-4b5f-8c6d-7e8f9a0b1c2d", "0b9a8c7d-6e5f-4a3b-9c2d-1e0f2a3b4c5d"


def uid(name):   # lower case, as in snapshots
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "openpresenter-fixture/" + name))


PLAIN = {"color", "bounds", "size", "origin", "point", "range"}   # kept as one plain value


def c(v, key=""):
    """A document as ProPresenter stores it: maps and lists are Loro containers, except small values."""
    if isinstance(v, dict) and not (len(v) == 1 and next(iter(v)).startswith("$")) and key not in PLAIN:
        return {"$map": {k: c(x, k) for k, x in v.items()}}
    if isinstance(v, list):
        return {"$list": [c(x) for x in v]}
    return v


def one(tag, value):   # a oneof
    return {"__tag": tag, tag: value}


def color(r, g, b):
    return {"red": r, "green": g, "blue": b, "alpha": 1.0}


def node(kind, name, data, children=None, /, **meta):
    n = {"meta": {"uuid": uid(name), "Kind": c(one(kind, data)), **meta}}
    if children is not None:
        n["children"] = children
    return n


def rtf(text):
    body = "\\\n".join("".join(ch if ord(ch) < 128 else f"\\uc0\\u{ord(ch)} " for ch in line) for line in text.split("\n"))
    return {"$bytes": "{\\rtf1\\ansi\\ansicpg1252\\cocoartf2761\n{\\fonttbl\\f0\\fswiss\\fcharset0 Helvetica;}\n{\\colortbl;\\red255\\green255\\blue255;}\n"
                      "\\pard\\qc\\partightenfactor0\n\n\\f0\\fs120 \\cf1 " + body + "}"}


def element(name, text):
    return {"element": {"uuid": uid(name), "name": "Text", "opacity": 1.0, "bounds": {"origin": {"x": 100.0, "y": 100.0}, "size": {"width": 1720.0, "height": 880.0}},
                        "fill": {"enable": False, "FillType": one("color", color(0.0, 0.0, 0.0))}, "stroke": None, "shadow": None, "Mask": {"__tag": None},
                        "text": {"rtf_data": rtf(text), "vertical_alignment": "VERTICAL_ALIGNMENT_MIDDLE"}}, "info": 3}


def slide(name, texts):
    return {"uuid": uid(name + "/slide"), "size": {"width": 1920.0, "height": 1080.0}, "elements": [element(f"{name}/{i}", t) for i, t in enumerate(texts)],
            "element_build_order_v2": [uid(f"{name}/0")]}


def action(name, tag, data, kind):
    return {"uuid": uid(name), "name": name.split("/")[-1], "isEnabled": True, "type": kind, "ActionTypeData": one(tag, data), "label": None}


def cue(name, texts, extra=(), label="", prop=False):
    s = one("prop", {"base_slide": slide(name, texts)}) if prop else one("presentation", {"base_slide": slide(name, texts), "notes": {"rtf_data": rtf("")}})
    return {"uuid": uid(name), "name": label, "is_enabled": True, "completion_target_type": 0, "completion_action_type": "COMPLETION_ACTION_TYPE_LAST",
            "actions": [action(name + "/a", "slide", {"Slide": s}, "ACTION_TYPE_PROP_SLIDE" if prop else 11), *extra]}


def media(name, url, kind="image"):
    m = {"uuid": uid(name), "asset_id": uid(name + "/asset"), "identity_schema_version": "1", "metadata": {"format": url["RelativeFilePath"]["local"]["path"].split(".")[-1]},
         "TypeProperties": one(kind, {"file": {"local_url": url}, "source": {"SourceType": one("file", {"url": url})}})}
    return action(name + "/action", "media", {"element": m, "layer_type": "LAYER_TYPE_BACKGROUND", "MediaType": one(kind, {})}, "ACTION_TYPE_MEDIA")


def url(path, windows=False):
    if windows:
        path = path.replace("/", "\\")
        full = f"C:\\Users\\Someone\\AppData\\Roaming\\RenewedVision\\ProPresenter\\Workspaces\\{MAIN}\\{path}"
    else:
        full = f"file:///Users/someone/Library/Application%20Support/RenewedVision/ProPresenter/Workspaces/{MAIN}/" + path.replace(" ", "%20")
    return {"platform": 2 if windows else 1, "Storage": one("absolute_string", full), "RelativeFilePath": one("local", {"root": 10, "path": path})}


def song(name, groups, loose=(), arrangements=()):
    """groups: [(name, colour, [cue])]. The cues are a map in no order, the tree has the order."""
    cues = {q["uuid"]: c(q) for q in [q for _, _, qs in groups for q in qs] + list(loose)}
    tree = [node("group", f"{name}/{g}", {"name": g, "color": col, "application_group_identifier": uid("group/" + g)},
                 [{"meta": {"uuid": q["uuid"], "Kind": c(one("cue", {}))}} for q in qs]) for g, col, qs in groups]
    return {"uuid": uid(name), "name": "An older name", "category": "", "notes": "", "value_array_migration_version": 2, "a_field_from_the_future": 7,
            "arrangements": [{"uuid": uid(f"{name}/{a}"), "name": a, "group_identifiers_v2": [uid(f"{name}/{g}") for g in gs]} for a, gs in arrangements],
            "selected_arrangement": uid(f"{name}/{arrangements[0][0]}") if arrangements else None,
            "ccli": {"song_title": "Amazing Grace", "author": "John Newton", "copyright_year": 1779, "display": True}, "last_date_used": None,
            "cues": {"$map": cues}, "cue_group_placements": {"$tree": tree}}


BLUE, RED = color(0.25, 0.5, 0.75), color(0.75, 0.25, 0.25)
LIGHTS = {"identification": {"parameter_uuid": uid("macro/Lights").upper(), "parameter_name": "Lights"}}
grace = song("grace", [
    ("Verse 1", BLUE, [cue("grace/1", ["Amazing grace! how sweet the sound,\nThat saved a wretch; like me!"], [media("grace/bg", url("Media/Assets/blue sky.png"))], "Start"),
                       cue("grace/2", ["I once was lost, but now am found,\nWas blind, but now I see."])]),
    ("Verse 2", RED, [cue("grace/3", ["\u2019Twas grace that taught my heart to fear,\nAnd grace my fears relieved;"], [action("grace/macro", "macro", LIGHTS, "ACTION_TYPE_MACRO")])]),
    ("Ending", BLUE, [cue("grace/4", ["Amen", "Second box"])]),
], [cue("grace/5", ["A slide in no group"])], [("Short", ["Verse 2", "Verse 1"]), ("Twice", ["Verse 1", "Verse 1", "Ending"])])
later = song("later", [("Verse 1", BLUE, [cue("later/1", ["Words that are only in the write-ahead log"])])])


def item(name, tag, data):
    return node("item", name, {"is_hidden": False, "ItemType": one(tag, data)}, name=name.split("/")[-1])


def presentation(name, path, arrangement=""):
    link = {"platform": 1, "Storage": {"__tag": None}, "RelativeFilePath": one("local", {"root": 10, "path": f"Libraries/{path}.pro"})}
    return item(name, "presentation", {"document_path": link, "arrangement": arrangement and uid(arrangement) or None, "arrangement_name": arrangement.split("/")[-1]})


def media_item(name, *args):
    return item(name, "cue", {"uuid": uid(name + "/cue"), "is_enabled": True, "actions": [media(name + "/media", *args)]})


def playlists(kids):
    return {"type": 1, "playlists": {"$tree": [node("group", "root", {}, kids, name="PLAYLISTS")]}, "live_video_playlist_nodes": {"$tree": []}, "tags": []}


library = playlists([
    node("group", "pl/Sundays", {}, [node("playlist", "pl/First Sunday", {"LinkData": {"__tag": None}}, [
        item("it/Welcome", "header", {"color": RED, "actions": []}),
        presentation("it/Amazing Grace", "Hymns/Amazing Grace", "grace/Twice"),
        presentation("it/Later", "Default/Later"),
        presentation("it/Not Here", "Hymns/Not Here"),
        media_item("it/Picture", url("Media/Assets/blue sky.png", True)),
    ], name="First Sunday")], name="Sundays"),
    node("playlist", "pl/Empty", {"LinkData": {"__tag": None}}, [], name="Empty")])
bin_ = playlists([node("playlist", "mb/Backgrounds", {}, [media_item("mb/sky", url("Media/Assets/blue sky.png")), media_item("mb/gone", url("Media/Assets/gone.png"))], name="Backgrounds")])
audio = playlists([node("playlist", "au/Walk In", {}, [media_item("au/tone", url("Media/Audio/tone.wav"), "audio")], name="Walk In")])
theme = {"slides": [{"name": "Lyrics", "base_slide": slide("theme/1", ["Lyrics"]), "actions": [media("theme/bg", url("Themes/Plain/Assets/corner.png"))]},
                    {"name": "Title", "base_slide": slide("theme/2", ["Title"]), "actions": []}]}
fixed = {
    "Groups": {"groups": [{"uuid": uid("group/Verse 1").upper(), "name": "Verse 1", "color": BLUE, "hotKey": None},
                          {"uuid": uid("group/Response").upper(), "name": "Response", "color": RED, "hotKey": None}]},
    "Labels": {"labels": [{"text": "Start", "color": RED}]},
    "Macros": {"macros": [], "macro_collections": [{"uuid": uid("macros").upper(), "name": "Sunday", "items": [], "macros": [
        {"uuid": uid("macro/Lights").upper(), "name": "Lights", "color": BLUE, "image_type": 14, "actions": [action("macro/clear", "clear", {"target_layer": 0}, 5)]}]}]},
    "Props": {"cues": [], "transition": None, "prop_collections": [{"uuid": uid("props"), "name": "Props", "items": [], "cues": [cue("prop/Logo", ["Logo"], prop=True, label="Logo")]}]},
    "Timers": {"clock": {"format": "h:mm a"}, "timers": [{"uuid": uid("timer/Start"), "name": "Service Start", "configuration": None}]},
    "Messages": {"messages": [{"uuid": uid("msg/Car"), "title": "Car", "message_text": "Please move car ${Plate}", "template": None, "clear_type": 0,
                               "tokens": [{"uuid": uid("msg/Plate"), "TokenType": one("text", {"name": "Plate"})}], "token_values": []}]},
    "Stage": {"layouts": [{"uuid": uid("stage/Band"), "name": "Band", "slide": slide("stage/Band", ["Now"])}]},
    "ClearGroups": {"groups": [{"uuid": uid("clear/Reset"), "name": "Reset", "layer_targets": [{"target_layer": 0}], "image_type": 11, "icon_tint_color": None}]},
    "Workspace": {"pro_screens": []}, "Calendar": {"name": "x"},
}
local = {"Timers": {"timers": [{"uuid": uid("timer/Start"), "configuration": {"allows_overrun": True, "TimerType": one("countdown", {"duration": 300.0})}}]},
         "PlaylistLibrary": {"node_states": [{"uuid": uid("pl/Sundays"), "expanded": True}]}}

STREAMS = """CREATE TABLE workspace_streams (document_id BLOB NOT NULL, scope INTEGER NOT NULL, location_type INTEGER NOT NULL, kind TEXT NOT NULL,
  core_path TEXT, availability INTEGER NOT NULL, snapshot BLOB, version_vector BLOB, sha256 BLOB, byte_count INTEGER NOT NULL, updated_at_ms INTEGER NOT NULL,
  last_shared_version_vector BLOB, last_shared_version_vector_absence_reason INTEGER, core_path_key TEXT, PRIMARY KEY(document_id, scope))"""


def insert(db, rows):
    """rows: (kind, core_path, scope, document, or None if it was not downloaded)"""
    lines = "".join(json.dumps(c(doc)["$map"]) + "\n" for _, _, _, doc in rows if doc is not None)
    made = iter(subprocess.run([sys.argv[1]], input=lines, capture_output=True, text=True, check=True).stdout.split())
    for kind, path, scope, doc in rows:
        b = bytes.fromhex(next(made)) if doc is not None else None
        db.execute("INSERT INTO workspace_streams VALUES (?,?,?,?,?,?,?,?,?,?,?,?,?,?)", (
            uuid.UUID(uid(f"{kind}/{path}")).bytes, scope, 1 if path else 0, kind, path, 0 if b else 1, b, b"\0" if b else None, hashlib.sha256(b).digest() if b else None,
            len(b or b""), 1_790_000_000_000, None, 2, path and path.lower()))
    db.commit()


def database(file, fill, more=None):
    """What more() writes stays in the -wal, as ProPresenter leaves it on macOS."""
    file.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        work = pathlib.Path(tmp) / "db"
        db = sqlite3.connect(work)
        db.execute("PRAGMA journal_mode=WAL")
        fill(db)
        db.commit()
        db.execute("PRAGMA wal_checkpoint(TRUNCATE)")
        if more:
            more(db)
            shutil.copyfile(f"{work}-wal", f"{file}-wal")
        shutil.copyfile(work, file)
        db.close()


def png(path, rgb, side=8):
    def chunk(t, d):
        return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d))
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", side, side, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress((b"\0" + bytes(rgb) * side) * side)) + chunk(b"IEND", b""))


def main_store(db):
    db.execute(STREAMS)
    insert(db, [("Presentation", "Hymns/Amazing Grace", 0, grace), ("Presentation", "Hymns/Not Here", 0, None), ("Theme", "Plain/Theme", 0, theme),
                ("PlaylistLibrary", None, 0, library), ("PlaylistMedia", None, 0, bin_), ("PlaylistAudio", None, 0, audio),
                *((k, None, 0, d) for k, d in fixed.items()), *((k, None, 1, d) for k, d in local.items())])


def youth_store(db):
    db.execute(STREAMS)
    insert(db, [("Presentation", "Default/Games", 0, later)])


def registry(db):
    db.execute("CREATE TABLE workspaces (local_uuid TEXT PRIMARY KEY NOT NULL, root_path TEXT NOT NULL UNIQUE, display_name TEXT NOT NULL, "
               "cloud_uuid TEXT UNIQUE, schema_version TEXT NOT NULL, availability TEXT NOT NULL)")
    db.execute("CREATE TABLE meta (key TEXT PRIMARY KEY NOT NULL, value TEXT NOT NULL)")
    db.executemany("INSERT INTO workspaces VALUES (?,?,?,?,?,?)", [(YOUTH, f"/nowhere/{YOUTH}", "Youth", uid("cloud"), "22.9.0", "local"),
                                                                   (MAIN, f"/nowhere/{MAIN}", "Main Campus", None, "22.9.0", "local")])
    db.execute("INSERT INTO meta VALUES ('active_local_uuid', ?)", (MAIN,))


ws = OUT / MAIN
database(ws / "DocumentStore/workspace-v1.sqlite3", main_store, lambda db: insert(db, [("Presentation", "Default/Later", 0, later)]))
database(OUT / YOUTH / "DocumentStore/workspace-v1.sqlite3", youth_store)
database(OUT / "registry-v1.sqlite3", registry)
png(ws / "Media/Assets/blue sky.png", (40, 90, 200))
png(ws / "Themes/Plain/Assets/corner.png", (200, 160, 40))
(ws / "Media/Audio").mkdir(exist_ok=True)
with wave.open(str(ws / "Media/Audio/tone.wav"), "wb") as w:
    w.setparams((1, 2, 8000, 0, "NONE", ""))
    w.writeframes(b"\0\0" * 800)
(ws / "Media/notes.txt").write_text("Not a media file.\n")
