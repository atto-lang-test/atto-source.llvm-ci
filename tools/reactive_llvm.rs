// Standalone trusted integer profile. Uses the repository frontend lexer.
// Only a fixed DAG with one observed multiplication and one effect is admitted.
#[allow(dead_code)]
#[path = "../frontend/src/diag.rs"]
mod diag;
#[path = "../frontend/src/lexer.rs"]
mod lexer;
use lexer::Tok::*;
use std::{collections::BTreeMap, io::Read};
type R<T> = Result<T, &'static str>;
struct Parser {
    tokens: std::vec::IntoIter<lexer::Tok>,
}
fn id(s: &str) -> lexer::Tok {
    Ident(s.into())
}
impl Parser {
    fn next(&mut self) -> R<lexer::Tok> {
        self.tokens.next().ok_or("unexpected end")
    }
    fn take(&mut self, ts: &[lexer::Tok]) -> R<()> {
        for t in ts {
            if self.next()? != *t {
                return Err("unexpected token");
            }
        }
        Ok(())
    }
    fn name(&mut self) -> R<String> {
        if let Ident(s) = self.next()? {
            let reserved = concat!(
                "const let val return pub fnc int if else then end for while true false await self ",
                "define actor task match switch select void bool main mut class struct import from ",
                "as module namespace static try catch finally throw raise panic trap defer recover ",
                "break continue null new fi do done loop unsafe spawn rt susp suspends"
            );
            if s.len() <= 128
                && s.starts_with(|c: char| c.is_ascii_lowercase())
                && s.bytes()
                    .all(|c| c.is_ascii_lowercase() || c.is_ascii_digit() || c == b'_')
                && !reserved.split_whitespace().any(|k| k == s)
            {
                return Ok(s);
            }
        }
        Err("invalid local")
    }
    fn number(&mut self) -> R<i64> {
        match self.next()? {
            Int(Some(v)) => v.try_into().map_err(|_| "overflow"),
            _ => Err("expected integer"),
        }
    }
}
#[derive(Clone, Copy)]
struct Binding {
    slot: usize,
    read: bool,
    write: bool,
}
fn compile(source: &str) -> R<String> {
    if source.contains('\0') {
        return Err("NUL in source");
    }
    let normalized = source
        .replace("\r\n", "\n")
        .replace(['\r', '\u{85}', '\u{2028}', '\u{2029}'], "\n");
    let tokens = lexer::lex(&normalized).map_err(|_| "lexical error")?;
    if tokens.len() > 2048 {
        return Err("token limit");
    }
    // The shared lexer strips separators. Check only actual integer spans,
    // using its one-based Unicode scalar positions and CRLF convention.
    let mut chars = normalized.chars().peekable();
    let (mut line, mut col) = (1, 1);
    for t in &tokens {
        if !matches!(t.tok, Int(_)) {
            continue;
        }
        while (line, col) < (t.pos.line, t.pos.col) {
            if chars.next().ok_or("invalid position")? == '\n' {
                line += 1;
                col = 1;
            } else {
                col += 1;
            }
        }
        let mut length = 0;
        let mut separator = false;
        while let Some(&c) = chars.peek() {
            if !c.is_ascii_digit() && c != '_' {
                break;
            }
            if length == 64 || (c == '_' && separator) {
                return Err("invalid integer");
            }
            separator = c == '_';
            chars.next();
            length += 1;
            col += 1;
        }
        if length == 0 || separator {
            return Err("invalid integer");
        }
    }
    let mut p = Parser {
        tokens: tokens
            .into_iter()
            .map(|t| t.tok)
            .collect::<Vec<_>>()
            .into_iter(),
    };
    let mut names = BTreeMap::<String, Binding>::new();
    let mut derived = None;
    let mut effect = false;
    let mut ir = String::from(
        "declare void @cell(ptr,i32,i64)
declare void @product(ptr,i32,i32,i64)
declare void @observe(ptr,i32,i32)
declare void @assign(ptr,i32,i64)
declare void @increase(ptr,i32,i64)
declare i64 @value(ptr,i32)
define i64 @atto_guest(ptr %g) {
",
    );
    p.take(&[
        id("pub"),
        id("fnc"),
        id("main"),
        LParen,
        RParen,
        Colon,
        id("int"),
        LBrace,
    ])?;
    loop {
        let first = p.next()?;
        if first == id("return") {
            let b = names.get(&p.name()?).ok_or("unknown result")?;
            if !b.read || (derived.is_some() && !effect) {
                return Err("unreadable result or unobserved computed");
            }
            p.take(&[Dot, id("get"), LParen, RParen, Semi, RBrace, Eof])?;
            ir += &format!(
                "  %r = call i64 @value(ptr %g,i32 {})\n  ret i64 %r\n}}\n",
                b.slot
            );
            return Ok(ir);
        }
        if first == id("const") {
            let key = p.name()?;
            let slot = names.len();
            if slot >= 64 || names.contains_key(&key) {
                return Err("duplicate or excessive locals");
            }
            p.take(&[Assign])?;
            let mut b = Binding {
                slot,
                read: false,
                write: false,
            };
            match p.next()? {
                Ident(s) if s == "Signal" => {
                    p.take(&[Lt, id("int"), Gt, LParen])?;
                    let v = p.number()?;
                    ir += &format!("  call void @cell(ptr %g,i32 {slot},i64 {v})\n");
                    b.read = true;
                    b.write = true;
                }
                Ident(s) if s == "Computed" && derived.is_none() => {
                    p.take(&[Lt, id("int"), Gt, LParen, LParen, RParen, Arrow])?;
                    let input = names.get(&p.name()?).ok_or("unknown source")?;
                    if !input.read {
                        return Err("cannot read writer");
                    }
                    p.take(&[Dot, id("get"), LParen, RParen, Star])?;
                    let factor = p.number()?;
                    derived = Some((slot, input.slot));
                    b.read = true;
                    ir += &format!(
                        "  call void @product(ptr %g,i32 {slot},i32 {},i64 {factor})\n",
                        input.slot
                    );
                }
                Ident(s) if s == "Effect" && !effect => {
                    p.take(&[LParen, LParen, RParen, Arrow, LBrace])?;
                    let sink = names.get(&p.name()?).ok_or("unknown sink")?;
                    p.take(&[Dot, id("set"), LParen])?;
                    let src = names.get(&p.name()?).ok_or("unknown computation")?;
                    let (computed, input) = derived.ok_or("missing computed")?;
                    if !sink.write || sink.slot == input || src.slot != computed {
                        return Err("invalid effect or feedback");
                    }
                    p.take(&[Dot, id("get"), LParen, RParen, RParen, Semi, RBrace])?;
                    ir += &format!(
                        "  call void @observe(ptr %g,i32 {computed},i32 {})\n",
                        sink.slot
                    );
                    effect = true;
                }
                Ident(s) => {
                    b = *names.get(&s).ok_or("unknown view")?;
                    if !(b.read && b.write) {
                        return Err("cannot upgrade view");
                    }
                    p.take(&[Dot])?;
                    match p.next()? {
                        Ident(m) if m == "read_only" => b.write = false,
                        Ident(m) if m == "write_only" => b.read = false,
                        _ => return Err("invalid view"),
                    }
                    p.take(&[LParen])?;
                }
                _ => return Err("invalid constructor"),
            }
            p.take(&[RParen, Semi])?;
            names.insert(key, b);
        } else if let Ident(key) = first {
            if derived.is_some() && !effect {
                return Err("write before computed observation");
            }
            let b = names.get(&key).ok_or("unknown target")?;
            if !b.write {
                return Err("write denied");
            }
            p.take(&[Dot])?;
            let op = match p.next()? {
                Ident(m) if m == "set" => {
                    p.take(&[LParen])?;
                    "assign"
                }
                Ident(m) if m == "update" && b.read => {
                    p.take(&[LParen, Pipe])?;
                    let arg = p.name()?;
                    p.take(&[Pipe, Arrow, id(&arg), Plus])?;
                    "increase"
                }
                _ => return Err("unsupported mutation"),
            };
            let v = p.number()?;
            p.take(&[RParen, Semi])?;
            ir += &format!("  call void @{op}(ptr %g,i32 {},i64 {v})\n", b.slot);
        } else {
            return Err("expected statement");
        }
    }
}
fn main() {
    let mut s = String::new();
    if std::io::stdin()
        .take(262145)
        .read_to_string(&mut s)
        .is_err()
        || s.len() > 262144
    {
        std::process::exit(2)
    }
    match compile(&s) {
        Ok(ir) => print!("{ir}"),
        Err(e) => {
            eprintln!("E_REACTIVE_INT: {e}");
            std::process::exit(2)
        }
    }
}
