//! `double` is an IEEE 754 binary64 number. `int / int` gives one
//! (atto-spec decisions/2026-12-31-int-division.md), and an int next to a
//! double converts to the nearest double.
#[path = "support/nominal_guest.rs"]
mod nominal_guest;
use nominal_guest::{compile, run};

fn check(source: &str) {
    assert_eq!(run(source), Some(42), "{source}");
}
fn rejects(body: &str, message: &str) {
    let source = format!("pub fnc main(): int {{ {body} return 0; }}");
    let error = compile(&source).expect_err(&source);
    assert!(error.contains(message), "{source}\n{error}");
}

#[test]
fn arithmetic_and_comparisons_follow_ieee() {
    check(
        "fnc half(int n): double { return n / 2; }
         pub fnc main(): int {
           if half(5) != 2.5 || half(-5) != -2.5 || half(4) != 2.0 { return 1; }
           val inf = 1 / 0; val nan = 0 / 0;
           if !(inf > 1.7e308) || !(-inf < -1.7e308) { return 2; }
           if nan == nan || !(nan != nan) || nan < 1.0 || nan > 1.0 || nan <= nan || nan >= nan { return 3; }
           val zero = 0.0;
           if -zero != zero || 1.0 / -zero != -inf { return 4; }
           if 0.1 + 0.2 == 0.3 || 0.1 + 0.2 != 0.30000000000000004 { return 5; }
           if 1.5e3 != 1500.0 || 2.5E-1 != 0.25 || 1_000.5 - 0.5 != 1e0 * 1000.0 { return 6; }
           return 42;
         }"
        .replace("1e0", "1.0")
        .as_str(),
    );
}

#[test]
fn an_int_next_to_a_double_converts() {
    check(
        "pub fnc main(): int {
           val int n = 7; let double x = 1.5;
           x = x + n; if x != 8.5 { return 1; }
           x = n * x - 1; if x != 58.5 { return 2; }
           if n / 2.0 != 3.5 || 7 / 2 != 3.5 { return 3; }
           if !(x > 58) || x < 0 || 2.0 != 2 || !(-3 == -3.0) { return 4; }
           // 2^53 + 1 is between two doubles; the even one is nearest.
           val int large = 9007199254740993;
           if 1.0 * large != 9007199254740992.0 { return 5; }
           // The smallest int divided by -1 is no error.
           val int least = -9223372036854775807 - 1;
           if least / -1 != 9223372036854775808.0 { return 6; }
           return 42;
         }",
    );
}

#[test]
fn doubles_live_in_objects_arrays_and_columns() {
    check(
        "define inverted class Body as
           pub let double x; pub let double v; pub val int id;
           pub constructor(double x, double v, int id) { self.x = x; self.v = v; self.id = id; }
           pub step(double dt): void { self.x = self.x + self.v * dt; return; }
         end
         define class World as
           val mut InvertedArray<Body> bodies; val mut Array<double> log;
           pub constructor() { self.bodies = new InvertedArray<Body>(); self.log = new Array<double>(); }
           pub add(double v): void { self.bodies.push(new Body(0.5, v, self.bodies.size)); return; }
           pub tick(double dt): void {
             for (borrow! mut b of self.bodies) { b.step(dt); }
             self.log.add(self.total()); return;
           }
           pub total(): double { let double sum = 0.0; for (const b of self.bodies) { sum = sum + b.x; } return sum; }
           pub logged(): double { let double sum = 0.0; for (const x of self.log) { sum = sum + x; } return sum; }
         end
         pub fnc main(): int {
           const mut w = new World();
           w.add(1.0); w.add(-2.0); w.add(0.25);
           for (let int i = 0; i < 4; i++) { w.tick(0.5); }
           // 1.5 - 0.375 * k for k = 1 .. 4
           if w.total() != 0.0 || w.logged() != 2.25 { return 1; }
           return 42;
         }",
    );
}

#[test]
fn doubles_pass_through_options_enums_lambdas_and_choices() {
    check(
        "define enum Shape { Circle { r: double }, Square { a: double } }
         fnc area(Shape s): double {
           return match s over on Circle { r } -> 3.0 * r * r, on Square { a } -> a * a, end;
         }
         fnc apply((fnc(double) => double) f, double x): double { return f(x); }
         fnc positive(double x): Option<double> { return x > 0 ? Some(x) : None; }
         pub fnc main(): int {
           if area(Shape.Circle { r: 2.0 }) + area(Shape.Square { a: 1.5 }) != 14.25 { return 1; }
           // Enums compare their fields as numbers, so NaN differs from itself.
           val nan = 0 / 0;
           if Shape.Circle { r: nan } == Shape.Circle { r: nan } || Shape.Circle { r: 0.0 } != Shape.Circle { r: -0.0 } { return 2; }
           val scale = 1.5;
           if apply(|x| -> x * scale, 3.0) != 4.5 { return 3; }
           if positive(0.25).unwrap_or(9.0) != 0.25 || positive(-1.0).unwrap_or(9.5) != 9.5 { return 4; }
           let double count = 0.5; count++; count = count + 2; if count != 3.5 { return 5; }
           return 42;
         }",
    );
}

#[test]
fn a_double_is_no_int() {
    rejects("val int n = 4 / 2;", "Integer.div_trunc");
    rejects("val int n = 2.0;", "a double does not become an int");
    rejects("val double x = 2;", "type mismatch");
    rejects("val x = 2.5 & 1;", "& is not defined for double");
    rejects(
        "val int n = 3; if n < 2.5 { return 1; }",
        "convert the int first",
    );
    rejects(
        "if 9007199254740993 == 1.5 { return 1; }",
        "convert the int first",
    );
    rejects("val x = 1.0e999;", "too large for a double");
}
