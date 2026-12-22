//! Makes test documents: one JSON object per line on stdin, one line of hexadecimal snapshot each on stdout.
//! A plain JSON value is stored as one value. {"$map": {…}}, {"$list": […]} and {"$tree": [{"meta": …, "children": […]}]}
//! become Loro containers, {"$bytes": "text"} becomes bytes.
use loro::{Container, ExportMode, LoroDoc, LoroList, LoroMap, LoroTree, LoroValue, TreeParentId};
use serde_json::Value;
use std::collections::HashMap;
use std::io::BufRead;

fn special<'a>(v: &'a Value, tag: &str) -> Option<&'a Value> {
    v.as_object().filter(|o| o.len() == 1)?.get(tag)
}

fn plain(v: &Value) -> LoroValue {
    if let Some(b) = special(v, "$bytes") {
        return LoroValue::Binary(b.as_str().unwrap().as_bytes().to_vec().into());
    }
    match v {
        Value::Array(a) => a.iter().map(plain).collect::<Vec<_>>().into(),
        Value::Object(o) => o.iter().map(|(k, v)| (k.clone(), plain(v))).collect::<HashMap<_, _>>().into(),
        v => LoroValue::from(v.clone()),
    }
}

fn container(v: &Value) -> Option<Container> {
    if special(v, "$map").is_some() {
        Some(Container::Map(LoroMap::new()))
    } else if special(v, "$list").is_some() {
        Some(Container::List(LoroList::new()))
    } else if special(v, "$tree").is_some() {
        Some(Container::Tree(LoroTree::new()))
    } else {
        None
    }
}

fn fill(c: &Container, v: &Value) {
    match c {
        Container::Map(m) => fill_map(m, &v["$map"]),
        Container::List(l) => {
            for (i, x) in v["$list"].as_array().unwrap().iter().enumerate() {
                match container(x) {
                    Some(c) => fill(&l.insert_container(i, c).unwrap(), x),
                    None => l.insert(i, plain(x)).unwrap(),
                }
            }
        }
        Container::Tree(t) => {
            t.enable_fractional_index(0);
            nodes(t, TreeParentId::Root, &v["$tree"]);
        }
        _ => unreachable!(),
    }
}

fn fill_map(m: &LoroMap, v: &Value) {
    for (k, x) in v.as_object().unwrap() {
        match container(x) {
            Some(c) => fill(&m.insert_container(k, c).unwrap(), x),
            None => m.insert(k, plain(x)).unwrap(),
        }
    }
}

// Made last to first, so that only the tree's own order gives the right one.
fn nodes(t: &LoroTree, parent: TreeParentId, v: &Value) {
    for n in v.as_array().unwrap().iter().rev() {
        let id = t.create_at(parent, 0).unwrap();
        fill_map(&t.get_meta(id).unwrap(), &n["meta"]);
        if n["children"].is_array() {
            nodes(t, TreeParentId::Node(id), &n["children"]);
        }
    }
}

fn main() {
    for line in std::io::stdin().lock().lines() {
        let doc = LoroDoc::new();
        doc.set_peer_id(1).unwrap();
        fill_map(&doc.get_map("root"), &serde_json::from_str(&line.unwrap()).unwrap());
        doc.commit();
        let bytes = doc.export(ExportMode::Snapshot).unwrap();
        println!("{}", bytes.iter().map(|b| format!("{b:02x}")).collect::<String>());
    }
}
