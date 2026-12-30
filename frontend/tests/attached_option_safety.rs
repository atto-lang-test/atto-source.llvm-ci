use atto_compiler::{compile, compile_isolated_core, compile_struct_native_c};

fn reject(source: &str) {
    for outcome in [
        compile(source),
        compile_isolated_core(source),
        compile_struct_native_c(source).map(String::into_bytes),
    ] {
        assert!(outcome.is_err(), "unexpected admission: {source}");
    }
}

#[test]
fn option_payload_cannot_escape_or_mask_incomplete_initialization() {
    for body in [
        "self.n=x;",
        "self.n=x+1;",
        "if (x==None){self.n=1;}",
        "if (x==Some(false)){self.n=42;}else{self.n=0;}",
        "if (x is omitted){self.n=42;}else{self.n=0;}",
        "if (x==Some(1)){self.n=42;self.n=0;}else{self.n=0;}",
    ] {
        reject(&format!(
            "define struct A {{int n;}} with {{constructor(int? x){{{body}}}}}
            fnc main():int{{const A a=A::make(None);return a.n;}}"
        ));
    }
}
#[test]
fn defaults_require_literals_and_option_types() {
    for param in [
        "int? x? ??= true",
        "bool? x? ?= Some(0)",
        "int? x? ??= 2+3",
        "int? x? ?= 3 ?= 4",
        "int? x? ??= 3 ??= 4",
        "int? x ?= 3 ??= 1",
        "int? x? ? = 3",
        "int? x? ??= Some(None)",
        "int? x? ??= 9223372036854775808",
        "int? x? ?= 4 ??= Some(2+2)",
        "int? mut x",
        "Option<Option<int>> x",
    ] {
        reject(&format!(
            "define struct A {{int n;}} with {{constructor({param}){{self.n=1;}}}}
            fnc main():int{{const A a=A::make(None);return a.n;}}"
        ));
    }
}
#[test]
fn expanded_option_slots_respect_parameter_limit() {
    for count in [10, 11] {
        let params = (0..count)
            .map(|i| format!("int? x{i}?"))
            .collect::<Vec<_>>()
            .join(",");
        let src = format!(
            "define struct A {{int n;}} with {{constructor({params}){{self.n=42;}}}}
            fnc main():int{{const A a=A::make();return a.n;}}"
        );
        if count == 10 {
            compile(&src).unwrap();
        } else {
            reject(&src);
        }
    }
}
