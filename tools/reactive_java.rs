// JVM differential test emitter for the bounded signal plan.
// This is independent of the production Java frontend and GraalVM runtime.
use atto_compiler::reactive_plan::{parse, Op};
use std::io::Read;
fn emit(source: &str) -> Result<String, &'static str> {
    let mut out = String::from("public final class ReactiveGuest { public static long run() {\n");
    let mut expressions = String::new();
    let mut observers = Vec::new();
    for op in parse(source)? {
        match op {
            Op::Cell(d, v) => out += &format!("long v{d} = {v}L;\n"),
            Op::Product(d, s, k) => {
                let expr = format!("Math.multiplyExact(v{s}, {k}L)");
                out += &format!("long v{d} = {expr};\n");
                expressions += &format!("v{d} = {expr};\n");
            }
            Op::Choose(d, f, a, b) => {
                let expr = format!("v{f} != 0 ? v{a} : v{b}");
                out += &format!("long v{d} = {expr};\n");
                expressions += &format!("v{d} = {expr};\n");
            }
            Op::Observe(s, d) => {
                out += &format!("long previous{d} = v{s}; v{d} = v{s};\n");
                observers.push((s, d));
            }
            Op::Assign(d, v) | Op::Increase(d, v) => {
                if matches!(op, Op::Increase(..)) {
                    out += &format!("v{d} = Math.addExact(v{d}, {v}L);\n");
                } else {
                    out += &format!("v{d} = {v}L;\n");
                }
                out += &expressions;
                for (src, sink) in &observers {
                    out += &format!("if (previous{sink} != v{src}) {{ previous{sink} = v{src}; v{sink} = v{src}; }}\n");
                }
            }
            Op::Return(d) => out += &format!("return v{d};\n"),
        }
        if out.len() > 65536 {
            return Err("reactive expansion limit");
        }
    }
    out += "} public static void main(String[] args) { System.out.println(run()); } }";
    Ok(out)
}
fn main() {
    let mut src = String::new();
    if std::io::stdin()
        .take(65537)
        .read_to_string(&mut src)
        .is_err()
        || src.len() > 65536
    {
        std::process::exit(2)
    }
    match emit(&src) {
        Ok(out) => println!("{out}"),
        Err(e) => {
            eprintln!("E_REACTIVE_INT: {e}");
            std::process::exit(2)
        }
    }
}
