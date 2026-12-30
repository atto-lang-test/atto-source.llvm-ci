// Hosted, straight-line integer signals. Both entry points use this parser.
use crate::lexer;
use lexer::Tok::*;
use std::collections::{BTreeMap, BTreeSet};

pub fn uses_signals(tokens: &[lexer::Token]) -> bool {
    tokens.windows(3).any(|w| {
        matches!((&w[0].tok, &w[1].tok, &w[2].tok),
            (Assign, Ident(name), Lt) if name == "Signal")
    })
}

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
    boolean: bool,
}

#[derive(Clone, Copy)]
pub enum Op {
    Cell(usize, i64),
    Product(usize, usize, i64),
    Choose(usize, usize, usize, usize),
    Observe(usize, usize),
    Assign(usize, i64),
    Increase(usize, i64),
    Return(usize),
}

impl Parser {
    fn literal(&mut self, boolean: bool) -> R<i64> {
        if !boolean {
            return self.number();
        }
        match self.next()? {
            Ident(v) if v == "true" => Ok(1),
            Ident(v) if v == "false" => Ok(0),
            _ => Err("expected bool"),
        }
    }
    fn read_slot(&mut self, names: &BTreeMap<String, Binding>, boolean: bool) -> R<usize> {
        let b = names.get(&self.name()?).ok_or("unknown input")?;
        if !b.read || b.boolean != boolean {
            return Err("invalid read or input type");
        }
        self.take(&[Dot, id("get"), LParen, RParen])?;
        Ok(b.slot)
    }
}

// Keep the ordinary lexer unchanged for non-reactive sources.
pub fn lex_for_dispatch(source: &str) -> Result<Vec<lexer::Token>, crate::diag::Diagnostic> {
    if source.contains(['\r', '\u{85}', '\u{2028}', '\u{2029}']) {
        if let Ok(tokens) = lexer::lex(&normalize_lines(source)) {
            if uses_signals(&tokens) {
                return Ok(tokens);
            }
        }
    }
    lexer::lex(source)
}

fn normalize_lines(source: &str) -> String {
    source
        .replace("\r\n", "\n")
        .replace(['\r', '\u{85}', '\u{2028}', '\u{2029}'], "\n")
}

pub fn parse(source: &str) -> R<Vec<Op>> {
    if source.contains('\0') {
        return Err("NUL in source");
    }
    let normalized = normalize_lines(source);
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
    // Declaration order is topological. Every leaf must have a direct
    // observer before mutation, so eager evaluation never visits dead nodes.
    let mut derived = BTreeSet::new();
    let mut pending = BTreeSet::new();
    let mut inputs = BTreeSet::new();
    let mut sinks = BTreeSet::new();
    let mut ops = Vec::new();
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
            if !b.read || b.boolean || !pending.is_empty() {
                return Err("unreadable result or unobserved computed");
            }
            p.take(&[Dot, id("get"), LParen, RParen, Semi, RBrace, Eof])?;
            ops.push(Op::Return(b.slot));
            return Ok(ops);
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
                boolean: false,
            };
            match p.next()? {
                Ident(s) if s == "Signal" => {
                    p.take(&[Lt])?;
                    b.boolean = match p.next()? {
                        Ident(t) if t == "int" => false,
                        Ident(t) if t == "bool" => true,
                        _ => return Err("unsupported signal type"),
                    };
                    p.take(&[Gt, LParen])?;
                    ops.push(Op::Cell(slot, p.literal(b.boolean)?));
                    b.read = true;
                    b.write = true;
                }
                Ident(s) if s == "Computed" && sinks.is_empty() => {
                    p.take(&[Lt, id("int"), Gt, LParen, Pipe, Pipe, Arrow])?;
                    if p.tokens.as_slice().first() == Some(&LBrace) {
                        p.take(&[LBrace, id("if")])?;
                        let flag = p.read_slot(&names, true)?;
                        p.take(&[id("then"), id("return")])?;
                        let a = p.read_slot(&names, false)?;
                        p.take(&[Semi, id("fi"), id("return")])?;
                        let b = p.read_slot(&names, false)?;
                        p.take(&[Semi, RBrace])?;
                        // Inactive arms must not force evaluation of a computed.
                        if derived.contains(&a) || derived.contains(&b) {
                            return Err("selector requires signal arms");
                        }
                        inputs.extend([flag, a, b]);
                        ops.push(Op::Choose(slot, flag, a, b));
                    } else {
                        let input = p.read_slot(&names, false)?;
                        p.take(&[Star])?;
                        let factor = p.number()?;
                        inputs.insert(input);
                        pending.remove(&input);
                        ops.push(Op::Product(slot, input, factor));
                    }
                    derived.insert(slot);
                    pending.insert(slot);
                    b.read = true;
                }
                Ident(s) if s == "Effect" => {
                    p.take(&[LParen, Pipe, Pipe, Arrow, LBrace])?;
                    let sink = names.get(&p.name()?).ok_or("unknown sink")?;
                    p.take(&[Dot, id("set"), LParen])?;
                    let src = names.get(&p.name()?).ok_or("unknown computation")?;

                    if !sink.write
                        || sink.boolean
                        || inputs.contains(&sink.slot)
                        || !derived.contains(&src.slot)
                        || !sinks.insert(sink.slot)
                    {
                        return Err("invalid effect or feedback");
                    }
                    p.take(&[Dot, id("get"), LParen, RParen, RParen, Semi, RBrace])?;
                    ops.push(Op::Observe(src.slot, sink.slot));
                    pending.remove(&src.slot);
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
            if !pending.is_empty() {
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
                Ident(m) if m == "update" && b.read && !b.boolean => {
                    p.take(&[LParen, Pipe])?;
                    let arg = p.name()?;
                    p.take(&[Pipe, Arrow, id(&arg), Plus])?;
                    "increase"
                }
                _ => return Err("unsupported mutation"),
            };
            let v = p.literal(b.boolean)?;
            p.take(&[RParen, Semi])?;
            ops.push(if op == "assign" {
                Op::Assign(b.slot, v)
            } else {
                Op::Increase(b.slot, v)
            });
        } else {
            return Err("expected statement");
        }
    }
}

// Straight-line graphs have no escaping handles. Inline observed
// expressions after writes, forwarding only changed results to the sink.
// Identifiers and operators here are compiler-generated, never guest text.
pub fn scalar_body(source: &str) -> R<String> {
    let mut code = String::from("pub fnc main(): int {\n");
    let mut formulas = String::new();
    let mut effects = Vec::new();
    for op in parse(source)? {
        match op {
            Op::Cell(d, v) => code += &format!("let int rx{d} = {v};\n"),
            Op::Product(d, s, k) => {
                let compute = format!("rx{d} = rx{s} * {k};\n");
                code += &format!("let int rx{d} = 0;\n{compute}");
                formulas += &compute;
            }
            Op::Choose(d, f, a, b) => {
                let compute = format!("if rx{f} eq 1 then rx{d} = rx{a}; else rx{d} = rx{b}; fi\n");
                code += &format!("let int rx{d} = 0;\n{compute}");
                formulas += &compute;
            }
            Op::Observe(s, d) => {
                code += &format!("rx{d} = rx{s};\nlet int previous{d} = rx{s};\n");
                effects.push((s, d));
            }
            Op::Assign(d, v) | Op::Increase(d, v) => {
                let rhs = if matches!(op, Op::Increase(..)) {
                    format!("rx{d} + {v}")
                } else {
                    v.to_string()
                };
                code += &format!("rx{d} = {rhs};\n");
                code += &formulas;
                for (src, sink) in &effects {
                    code += &format!(
                        "if previous{sink} neq rx{src} then previous{sink} = rx{src}; rx{sink} = rx{src}; fi\n"
                    );
                }
            }
            Op::Return(d) => code += &format!("return rx{d};\n}}"),
        }
        if code.len() > 65536 {
            return Err("reactive expansion limit");
        }
    }
    Ok(code)
}
