//! Which messages a module with typed actors takes. The module says so itself, in a custom section that
//! `atto-nominal-wasm --tenant-vm` writes. A tenant can write anything there, so this accepts only the exact form and
//! hosts get what was parsed, never the section. A lie about a type harms only the tenant: the module checks every
//! message again, and hosts only use this to write messages for it and read its replies.
use crate::{quoted, refuse, sha256, Refused};

pub const SECTION: &str = "atto.tenant.actors.v1";
/// Two copies of the state and the instance have to fit into what the core gives an actor outside the cage.
pub const MAX_STATE_BYTES: u32 = 500 << 10;
const MAX_NAME_BYTES: usize = 4096;
const MAX_SHAPE_BYTES: usize = 64 << 10;
const MAX_SHAPE_DEPTH: u32 = 64;

/// A type that crosses the boundary of an actor, by its full name and by its shape.
#[derive(Debug, PartialEq)]
struct Wire<'a> {
    name: &'a str,
    schema: &'a str,
    shape: &'a str,
}
#[derive(Debug, PartialEq)]
struct Actor<'a> {
    name: &'a str,
    init: Option<Wire<'a>>,
    /// Each message, with its reply if the actor answers.
    messages: Vec<(Wire<'a>, Option<Wire<'a>>)>,
}
/// Kinds are numbered in the order of the actors, and `main` comes after them.
#[derive(Debug, PartialEq)]
pub struct Interface<'a> {
    pub state_bytes: u32,
    actors: Vec<Actor<'a>>,
    main: Option<Wire<'a>>,
}

/// What is left after one shape: `B I S N`, `T[a,b..]` with any number of parts, `A[a]`, `O[a]` or `R[a,b]`.
fn after_shape(text: &str, depth: u32) -> Option<&str> {
    let (kind, rest) = text.split_at_checked(1)?;
    if "BISN".contains(kind) {
        return Some(rest);
    }
    let parts = match kind {
        "T" => None,
        "A" | "O" => Some(1),
        "R" => Some(2),
        _ => return None,
    };
    let mut rest = rest.strip_prefix('[')?;
    let mut count = 0;
    if depth == 0 {
        return None;
    }
    if !rest.starts_with(']') {
        loop {
            rest = after_shape(rest, depth - 1)?;
            count += 1;
            match rest.strip_prefix(',') {
                Some(next) => rest = next,
                None => break,
            }
        }
    }
    let rest = rest.strip_prefix(']')?;
    (parts.is_none_or(|parts| parts == count)).then_some(rest)
}

fn named(text: &str) -> Result<&str, Refused> {
    if text.is_empty() || text.len() > MAX_NAME_BYTES || text.chars().any(char::is_control) {
        return refuse(format!("section {SECTION}: not a name"));
    }
    Ok(text)
}

impl<'a> Wire<'a> {
    fn read(words: &[&'a str]) -> Result<Self, Refused> {
        let [name, schema, shape] = *words else {
            return refuse(format!("section {SECTION}: a type needs a name, a schema and a shape"));
        };
        named(name)?;
        if schema != format!("atto.type.v1.{}", sha256::hex(name.as_bytes())) {
            return refuse(format!("section {SECTION}: the schema is not that of {name}"));
        }
        if shape.len() > MAX_SHAPE_BYTES || after_shape(shape, MAX_SHAPE_DEPTH) != Some("") {
            return refuse(format!("section {SECTION}: not a shape for {name}"));
        }
        Ok(Self { name, schema, shape })
    }

    fn json(&self) -> String {
        format!(
            r#"{{"type": {}, "schema": {}, "shape": {}}}"#,
            quoted(self.name),
            quoted(self.schema),
            quoted(self.shape)
        )
    }
}

fn or_null(wire: Option<&Wire>) -> String {
    wire.map_or("null".into(), Wire::json)
}

impl<'a> Interface<'a> {
    pub fn read(text: &'a str) -> Result<Self, Refused> {
        let bad = |line: &str| refuse(format!("section {SECTION}: unexpected line {line:?}"));
        let Some(text) = text.strip_suffix('\n') else { return bad("without an end") };
        let mut lines = text.split('\n');
        let first = lines.next().unwrap_or("");
        let state_bytes = match first.strip_prefix("state_bytes\t").map(|number| (number, number.parse::<u32>())) {
            Some((number, Ok(bytes))) if (1..=MAX_STATE_BYTES).contains(&bytes) && number == bytes.to_string() => bytes,
            _ => return bad(first),
        };
        let mut actors: Vec<Actor> = Vec::new();
        let mut main = None;
        for line in lines {
            let words: Vec<&str> = line.split('\t').collect();
            if main.is_some() {
                return bad(line); // it is the last one
            }
            let actor = actors.last_mut();
            match (words[0], actor) {
                ("actor", _) if words.len() == 2 => {
                    actors.push(Actor { name: named(words[1])?, init: None, messages: Vec::new() });
                }
                ("init", Some(actor)) if actor.init.is_none() && actor.messages.is_empty() => {
                    actor.init = Some(Wire::read(&words[1..])?);
                }
                ("message", Some(actor)) => actor.messages.push((Wire::read(&words[1..])?, None)),
                ("reply", Some(Actor { messages, .. })) => match messages.last_mut() {
                    Some((_, reply @ None)) => *reply = Some(Wire::read(&words[1..])?),
                    _ => return bad(line),
                },
                ("main", Some(_)) => main = Some(Wire::read(&words[1..])?),
                _ => return bad(line),
            }
        }
        if let Some(actor) = actors.iter().find(|actor| actor.messages.is_empty()) {
            return refuse(format!("section {SECTION}: actor {} takes no message", actor.name));
        }
        if actors.is_empty() {
            return refuse(format!("section {SECTION}: no actors"));
        }
        Ok(Self { state_bytes, actors, main })
    }

    pub fn actors(&self) -> usize {
        self.actors.len()
    }

    pub fn has_main(&self) -> bool {
        self.main.is_some()
    }

    /// contracts/tenant-vm-actors-v1 defines this file.
    pub fn json(&self, library_sha256: &str) -> String {
        let actors: Vec<String> = (self.actors.iter())
            .map(|actor| {
                let receives: Vec<String> = (actor.messages.iter())
                    .map(|(message, reply)| {
                        format!(
                            "        {{\"message\": {},\n         \"reply\": {}}}",
                            message.json(),
                            or_null(reply.as_ref())
                        )
                    })
                    .collect();
                format!(
                    "    {{\n      \"name\": {},\n      \"init\": {},\n      \"receives\": [\n{}\n      ]\n    }}",
                    quoted(actor.name),
                    or_null(actor.init.as_ref()),
                    receives.join(",\n")
                )
            })
            .collect();
        format!(
            "{{\n  \"schema\": \"atto-tenant-vm-actors-v1\",\n  \"library_sha256\": \"{library_sha256}\",\n  \
             \"state_bytes\": {},\n  \"actors\": [\n{}\n  ],\n  \"main\": {}\n}}\n",
            self.state_bytes,
            actors.join(",\n"),
            or_null(self.main.as_ref())
        )
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn wire(what: &str, name: &str, shape: &str) -> String {
        format!("{what}\t{name}\tatto.type.v1.{}\t{shape}\n", sha256::hex(name.as_bytes()))
    }
    fn whole() -> String {
        ["state_bytes\t64\nactor\tCart\n", &wire("init", "init Cart(int)", "T[I]"), &wire("message", "Add", "T[S,I]")]
            .concat()
            + &[&wire("reply", "Sum", "T[I,A[O[R[B,N]]],T[]]"), "actor\tLog\n", &wire("message", "String", "S")]
                .concat()
            + &wire("main", "int", "I")
    }

    #[test]
    fn reads_what_the_compiler_writes() {
        let text = whole();
        let interface = Interface::read(&text).unwrap();
        assert_eq!((interface.state_bytes, interface.actors(), interface.has_main()), (64, 2, true));
        assert_eq!(interface.actors[0].messages[0].1.as_ref().unwrap().name, "Sum");
        assert!(interface.actors[0].init.is_some() && interface.actors[1].messages[0].1.is_none());
        let json = interface.json("00");
        assert!(json.contains(r#""init": null"#) && json.contains(r#""reply": null"#), "{json}");
    }

    /// Whatever it is, a changed section is refused or has another meaning. It never panics.
    #[test]
    fn no_change_goes_unnoticed() {
        let text = whole();
        let interface = Interface::read(&text).unwrap();
        for at in 0..text.len() {
            if !text[..at].ends_with('\n') {
                assert!(Interface::read(&text[..at]).is_err(), "{at}");
            }
            for byte in 0..128u8 {
                let mut changed = text.clone().into_bytes();
                changed[at] = byte;
                let changed = String::from_utf8(changed).unwrap();
                let same = changed == text || matches!(Interface::read(&changed), Ok(other) if other == interface);
                assert_eq!(same, changed == text, "{changed}");
            }
        }
    }

    #[test]
    fn refuses_what_does_not_belong() {
        let (message, reply, main) = (wire("message", "M", "I"), wire("reply", "R", "I"), wire("main", "int", "I"));
        let actor = "state_bytes\t64\nactor\tA\n";
        let cases = [
            String::new(),
            "state_bytes\t0\n".into(),
            "state_bytes\t064\n".into(),
            format!("state_bytes\t{}\nactor\tA\n{message}", MAX_STATE_BYTES + 1),
            "state_bytes\t64\n".into(),
            format!("state_bytes\t64\n{message}"),
            format!("state_bytes\t64\n{main}"),
            actor.into(),
            format!("{actor}{reply}"),
            format!("{actor}{message}{reply}{reply}"),
            format!("{actor}{message}{main}{message}"),
            format!("{actor}{message}{}", wire("init", "init A(int)", "T[I]")),
            format!("{actor}{message}\n"),
            format!("{actor}{message}actor\tA\tB\n{message}"),
            format!("{actor}message\tM\tatto.type.v1.{}\tI\n", sha256::hex(b"N")),
            format!("{actor}{}", wire("message", "M\u{1}", "I")),
            format!("{actor}{}", wire("message", "", "I")),
        ];
        for case in cases {
            assert!(Interface::read(&case).is_err(), "{case}");
        }
        let deep = |depth: usize| "A[".repeat(depth) + "I" + &"]".repeat(depth);
        for bad in [
            "",
            "X",
            "II",
            "I,I",
            "T",
            "T[",
            "T[I",
            "T[I,]",
            "T[,I]",
            "A[]",
            "A[I,I]",
            "O[]",
            "R[I]",
            "R[I,I,I]",
            "é",
            &deep(65),
        ] {
            assert!(Interface::read(&format!("{actor}{}", wire("message", "M", bad))).is_err(), "{bad}");
        }
        for good in ["T[]", "T[T[],I]", &deep(64)] {
            assert!(Interface::read(&format!("{actor}{}", wire("message", "M", good))).is_ok(), "{good}");
        }
    }
}
