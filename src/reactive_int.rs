use crate::reactive_plan::{parse, Op};

pub fn compile(source: &str) -> Result<String, &'static str> {
    let mut ir = String::from(
        "declare void @cell(ptr,i32,i64)
declare void @rx_sum(ptr,i32,i32,i32)
declare void @rx_notify(ptr,i32,i32)
declare void @product(ptr,i32,i32,i64)
declare void @choose_cell(ptr,i32,i32,i32,i32)
declare void @observe(ptr,i32,i32)
declare void @assign(ptr,i32,i64)
declare void @increase(ptr,i32,i64)
declare i64 @value(ptr,i32)
define i64 @atto_guest(ptr %g) {
",
    );

    let mut guards = Vec::new();
    for (i, op) in parse(source)?.into_iter().enumerate() {
        ir += &match op {
            Op::Cell(d, v) => format!("  call void @cell(ptr %g,i32 {d},i64 {v})\n"),
            Op::Equal(d,s,k) => format!("  %v{i} = call i64 @value(ptr %g,i32 {s})\n  %p{i} = icmp eq i64 %v{i}, {k}\n  %b{i} = zext i1 %p{i} to i64\n  call void @assign(ptr %g,i32 {d},i64 %b{i})\n"),
            Op::If(s,v) => {
                guards.push(i);
                format!("  %v{i} = call i64 @value(ptr %g,i32 {s})\n  %p{i} = icmp eq i64 %v{i}, {}\n  br i1 %p{i}, label %yes{i}, label %end{i}\nyes{i}:\n",i32::from(v))
            }
            Op::EndIf => {
                let start = guards.pop().ok_or("unbalanced reactive guard")?;
                format!("  br label %end{start}\nend{start}:\n")
            }
            Op::Choose(d, f, a, b) => {
                format!("  call void @choose_cell(ptr %g,i32 {d},i32 {f},i32 {a},i32 {b})\n")
            }
            Op::Sum(d, a, b) => format!("  call void @rx_sum(ptr %g,i32 {d},i32 {a},i32 {b})\n"),
            Op::Notify(s, d) => format!("  call void @rx_notify(ptr %g,i32 {s},i32 {d})\n"),
            Op::Product(d, s, k) => {
                format!("  call void @product(ptr %g,i32 {d},i32 {s},i64 {k})\n")
            }
            Op::Observe(s, d) => format!("  call void @observe(ptr %g,i32 {s},i32 {d})\n"),
            Op::Assign(d, v) => format!("  call void @assign(ptr %g,i32 {d},i64 {v})\n"),
            Op::Increase(d, v) => format!("  call void @increase(ptr %g,i32 {d},i64 {v})\n"),
            Op::Return(d) => format!("  %r = call i64 @value(ptr %g,i32 {d})\n  ret i64 %r\n}}\n"),
        };
    }
    if !guards.is_empty() {
        return Err("unclosed reactive guard");
    }
    Ok(ir)
}
