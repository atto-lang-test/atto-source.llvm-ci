//! Closed actor lifecycle profile. No fallback for unrecognized tokens.
use std::collections::VecDeque;

type Result<T> = std::result::Result<T, &'static str>;
struct Tokens<'a>(VecDeque<&'a str>);
impl<'a> Tokens<'a> {
    fn lex(src: &'a str) -> Result<Self> {
        if src.len() > 65536 || !src.is_ascii() {
            return Err("E_SOURCE");
        }
        let mut tokens = VecDeque::new();
        for line in src.split(['\r', '\n']) {
            let mut s = line.split_once("//").map_or(line, |p| p.0);
            while !s.is_empty() {
                s = s.trim_start();
                if s.is_empty() {
                    break;
                }
                let n = s
                    .bytes()
                    .take_while(|c| c.is_ascii_alphanumeric() || *c == b'_')
                    .count()
                    .max(1);
                tokens.push_back(&s[..n]);
                s = &s[n..];
            }
        }
        Ok(Self(tokens))
    }
    fn next(&mut self) -> Result<&'a str> {
        self.0.pop_front().ok_or("E_END")
    }
    fn accept(&mut self, t: &str) -> bool {
        if self.0.front() == Some(&t) {
            self.0.pop_front();
            true
        } else {
            false
        }
    }
    fn require(&mut self, s: &str) -> Result<()> {
        for t in s.split_ascii_whitespace() {
            if !self.accept(t) {
                return Err("E_UNSUPPORTED_ACTOR_PROFILE");
            }
        }
        Ok(())
    }
    fn name(&mut self) -> Result<&'a str> {
        let s = self.next()?;
        let reserved = "define serial actor receive main end return spawn val with under self \
                        await pub async routine supervisor int void workers stdio cpu gpu quantum";
        if !s.as_bytes()[0].is_ascii_alphabetic()
            || reserved.split_ascii_whitespace().any(|w| w == s)
        {
            return Err("E_NAME");
        }
        Ok(s)
    }
    fn number(&mut self) -> Result<i64> {
        let t = self.next()?;
        if t.len() > 1 && t.starts_with('0') {
            return Err("E_LITERAL");
        }
        t.parse().map_err(|_| "E_LITERAL")
    }
}
#[derive(Debug)]
struct Plan {
    serial: bool,
    stages: usize,
    input: i64,
    delta: i64,
}
fn parse(src: &str) -> Result<Plan> {
    let mut p = Tokens::lex(src)?;
    p.require("define")?;
    let serial = p.accept("serial");
    p.require("actor")?;
    let ty = p.name()?;
    p.require("as receive ( ActorMail < int >")?;
    let mail = p.name()?;
    p.require(") : void { self . send (")?;
    if p.name()? != mail {
        return Err("E_MAIL");
    }
    p.require(". value +")?;
    let delta = p.number()?;
    p.require(") ; self . end ( ) ; return ; } end pub async routine main ( ) : void {")?;
    let mut workers = Vec::new();
    while p.accept("val") {
        if workers.len() == 8 {
            return Err("E_STAGE_LIMIT");
        }
        let worker = p.name()?;
        if workers.contains(&worker) {
            return Err("E_DUPLICATE");
        }
        p.require("= spawn")?;
        if p.name()? != ty {
            return Err("E_ACTOR");
        }
        p.require("( )")?;
        if p.accept("under") {
            p.require("workers")?
        } else if p.accept("with") {
            p.require("{ supervisor = workers ; }")?
        } else {
            return Err("E_SUPERVISOR_REQUIRED");
        }
        p.require("; await")?;
        p.require(worker)?;
        p.require(". get_ready ( ) ;")?;
        workers.push(worker);
    }
    if workers.is_empty() {
        return Err("E_NO_ACTOR");
    }
    let mut replies = Vec::new();
    let mut input = 0;
    let mut value = 0;
    for &worker in &workers {
        p.require(worker)?;
        p.require(". send (")?;
        if let Some(&previous) = replies.last() {
            if p.name()? != previous {
                return Err("E_REPLY_BINDING");
            }
            p.require(". value")?;
        } else {
            input = p.number()?;
            value = input;
        }
        value = value.checked_add(delta).ok_or("E_OVERFLOW")?;
        p.require(") ; val")?;
        let reply = p.name()?;
        if workers.contains(&reply) || replies.contains(&reply) {
            return Err("E_DUPLICATE");
        }
        replies.push(reply);
        p.require("= ( await")?;
        p.require(worker)?;
        p.require(". outputs . next ( ) ) . value . unwrap ( ) ;")?;
    }
    p.require("stdio . stdout . write (")?;
    p.require(replies.last().ok_or("E_REPLY_BINDING")?)?;
    p.require(". value ) ;")?;
    for &worker in &workers {
        p.require("await")?;
        p.require(worker)?;
        p.require(". get_done ( ) ;")?;
    }
    p.require("return ; }")?;
    if !p.0.is_empty() {
        return Err("E_TRAILING");
    }
    Ok(Plan {
        serial,
        stages: workers.len(),
        input,
        delta,
    })
}

// Lower the actual mailbox payload, not the result of the static range check.
// The trusted root performs the bounded spawn/await/forward sequence.
pub fn compile(source: &str) -> Result<String> {
    let Plan {
        stages,
        serial,
        input,
        delta,
    } = parse(source)?;
    let mode = i32::from(serial);
    Ok(format!(
        r#"declare {{ i64, i1 }} @llvm.sadd.with.overflow.i64(i64, i64)
declare void @llvm.trap()
declare void @atto_supervised_ready(i32)
declare void @atto_supervised_reply_end(i32, i64)
declare i32 @atto_supervised_run(i32, i32, i64)

define void @atto_actor_init(i32 %kind) {{
  call void @atto_supervised_ready(i32 %kind)
  ret void
}}

define void @atto_actor_receive(i32 %kind, i64 %mail, i64 %sequence) {{
  %pair = call {{ i64, i1 }} @llvm.sadd.with.overflow.i64(i64 %mail, i64 {delta})
  %overflow = extractvalue {{ i64, i1 }} %pair, 1
  br i1 %overflow, label %invalid, label %reply
invalid:
  call void @llvm.trap()
  unreachable
reply:
  %value = extractvalue {{ i64, i1 }} %pair, 0
  call void @atto_supervised_reply_end(i32 %kind, i64 %value)
  ret void
}}

define i32 @main() {{
  %status = call i32 @atto_supervised_run(i32 {stages}, i32 {mode}, i64 {input})
  ret i32 %status
}}
"#
    ))
}

#[cfg(test)]
mod tests {
    use super::*;

    const SOURCE: &str = include_str!("../tests/supervised-actor-v1/ordinary.atto");

    #[test]
    fn reserved_bindings_and_source_boundary() {
        for word in ["cpu", "gpu", "quantum"] {
            for name in ["A1", "mail", "reply", "worker"] {
                let rename = |new: &str| {
                    SOURCE
                        .replace("under workers", "under PLACEHOLDER")
                        .replace(name, new)
                        .replace("under PLACEHOLDER", "under workers")
                };
                assert_eq!(parse(&rename(word)).unwrap_err(), "E_NAME");
                assert!(parse(&rename(&format!("{word}_task"))).is_ok());
            }
        }
        assert_eq!(parse(&" ".repeat(65537)).unwrap_err(), "E_SOURCE");
        assert!(parse(&format!("{SOURCE}// tail\rspawn A1();")).is_err());
        assert!(parse(&SOURCE.replace("self.end();", "")).is_err());
        assert!(parse(&SOURCE.replace("worker.send", "other.send")).is_err());
    }

    #[test]
    fn bounded_chain_checks_late_overflow_before_publication() {
        let mut src = SOURCE.split_once("  val worker").unwrap().0.to_owned();
        for i in 0..8 {
            src += &format!("val w{i} = spawn A1() under workers; await w{i}.get_ready();");
        }
        for i in 0..8 {
            let arg = if i == 0 {
                (i64::MAX - 8).to_string()
            } else {
                format!("r{}.value", i - 1)
            };
            src += &format!(
                "w{i}.send({arg}); val r{i} = (await w{i}.outputs.next()).value.unwrap();"
            );
        }
        src += "stdio.stdout.write(r7.value);";
        for i in 0..8 {
            src += &format!("await w{i}.get_done();");
        }
        src += "return; }";
        assert_eq!(parse(&src).unwrap().stages, 8);
        let overflow = src.replace(&(i64::MAX - 8).to_string(), &(i64::MAX - 7).to_string());
        assert_eq!(compile(&overflow).unwrap_err(), "E_OVERFLOW");
        assert_eq!(
            compile(&src.replace(
                "w0.send",
                "val w8 = spawn A1() under workers; await w8.get_ready(); w0.send"
            ))
            .unwrap_err(),
            "E_STAGE_LIMIT"
        );
    }
}
