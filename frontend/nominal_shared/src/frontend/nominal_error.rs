//! Error classes, `define class Foo extends Error as end`, and typed catch
//! clauses.
//!
//! Every error is one record: a code word and a message. The upper half of
//! the code word names the class, zero for plain Error, so a class survives
//! each boundary that carries the code. Widening to a parent changes only
//! the static type; the record and its identity stay the same.
//!
//! Classes have no fields and no constructor of their own yet, and their
//! inherited message is empty.

use super::*;

/// Built-in names that a declaration cannot take over.
pub(super) fn reserved(name: &str) -> Result<(), String> {
    if name == "Error" || capability(name) {
        return Err(error(format!("E_RESERVED: {name} is a built-in type")));
    }
    Ok(())
}
/// The marker interfaces that Error implements and its subclasses inherit.
pub(super) fn capability(name: &str) -> bool {
    matches!(name, "Throwable" | "Raisable" | "Panicable")
}
fn identity(class: usize) -> i64 {
    (class as i64 + 1) << 32
}
const CODE_MASK: i64 = 0xffff_ffff;

#[derive(Clone)]
pub(super) struct RawError {
    name: String,
    public: bool,
    parent: TypeSyntax,
}
pub(super) struct ErrorClass {
    public: bool,
    name: String,
    parent: Option<usize>,
}

impl Parser {
    pub(super) fn declares_error(&self) -> bool {
        self.tokens
            .get(self.at + 1)
            .is_some_and(|token| token == "extends")
    }
    pub(super) fn error_class(&mut self, public: bool) -> Result<RawError, String> {
        let name = self.name()?;
        reserved(&name)?;
        self.need("extends")?;
        let parent = self.ty(0)?;
        if self.eat("implements") {
            loop {
                let interface = self.ty(0)?;
                if !matches!(interface.name.as_slice(), [name] if capability(name)) {
                    return Err(error(
                        "E_ERROR_CLASS: an error class implements only Throwable, Raisable and Panicable",
                    ));
                }
                if !self.eat(",") {
                    break;
                }
            }
        }
        self.need("as")?;
        if !self.eat("end") {
            return Err(error(
                "E_ERROR_CLASS: an error class cannot have fields, methods or a constructor yet",
            ));
        }
        Ok(RawError {
            name,
            public,
            parent,
        })
    }
    /// The catch clauses of `guarded`: `catch {`, `catch (e) {` and
    /// `catch (Type e) {`. The first clause whose type matches runs; an error
    /// that none matches is thrown on, unchanged.
    pub(super) fn catches(&mut self, guarded: Vec<Stmt>, depth: usize) -> Result<Stmt, String> {
        let hidden = format!("$failure{}", self.at);
        let mut clauses = Vec::new();
        while self.eat("catch") {
            if matches!(clauses.last(), Some((None, _, _))) {
                return Err(error(
                    "E_CATCH_UNREACHABLE: an earlier catch takes every Error",
                ));
            }
            let mut ty = None;
            let mut name = hidden.clone();
            if self.eat("(") {
                if self
                    .tokens
                    .get(self.at + 1)
                    .is_none_or(|token| token != ")")
                {
                    let selected = self.ty(0)?;
                    let every = matches!(selected.name.as_slice(), [name] if name == "Error")
                        && selected.args.is_empty();
                    ty = (!every).then_some(selected);
                }
                name = self.name()?;
                self.need(")")?;
            }
            self.need("{")?;
            let body = self.statements(&["}"], depth + 1)?;
            self.need("}")?;
            clauses.push((ty, name, body));
        }
        if let [(None, _, _)] = clauses.as_slice() {
            let (_, name, body) = clauses.remove(0);
            return Ok(Stmt::Try(guarded, name, body));
        }
        if clauses.is_empty() {
            return Err(error("a try needs a catch or a finally"));
        }
        let mut handler = vec![Stmt::Throw(Expr::Name(hidden.clone()))];
        for (ty, name, body) in clauses.into_iter().rev() {
            let mut selected = Vec::new();
            if name != hidden {
                selected.push(Stmt::Let(
                    name,
                    None,
                    Expr::Caught(hidden.clone(), ty.clone()),
                    BindingFlavor::Read,
                ));
            }
            selected.extend(body);
            handler = match ty {
                Some(ty) => vec![Stmt::If(
                    Expr::IsError(hidden.clone(), ty),
                    selected,
                    handler,
                )],
                None => selected,
            };
        }
        Ok(Stmt::Try(guarded, hidden, handler))
    }
}

impl Declarations {
    pub(super) fn register_errors(&mut self) -> Result<(), String> {
        for unit in 0..self.units.len() {
            for raw in self.units[unit].errors.clone() {
                let key = (unit, raw.name.clone());
                if self.errors.len() == MAX_CLASSES {
                    return Err(error("error class limit"));
                }
                if self.class_names.contains_key(&key)
                    || self.interface_names.contains_key(&key)
                    || self.actor_names.contains_key(&key)
                    || self.error_names.insert(key, self.errors.len()).is_some()
                {
                    return Err(error("E_DUPLICATE: duplicate error class name"));
                }
                self.errors.push(ErrorClass {
                    public: raw.public,
                    name: raw.name,
                    parent: None,
                });
            }
        }
        for unit in 0..self.units.len() {
            for raw in self.units[unit].errors.clone() {
                let class = self.error_names[&(unit, raw.name.clone())];
                let syntax = TypeSyntax {
                    name: vec![raw.name.clone()],
                    args: vec![],
                    lifetime: None,
                };
                if self.resolve_type(unit, &syntax)? != Ty::ErrorClass(class) {
                    return Err(error(format!(
                        "E_RESERVED: {} is a built-in type",
                        raw.name
                    )));
                }
                self.errors[class].parent = match self.resolve_type(unit, &raw.parent)? {
                    Ty::Error => None,
                    Ty::ErrorClass(parent) => Some(parent),
                    _ => {
                        return Err(error(
                            "E_CLASS_EXTENDS: only Error and its subclasses can be extended",
                        ));
                    }
                };
            }
        }
        for class in 0..self.errors.len() {
            let mut at = class;
            for _ in 0..self.errors.len() {
                match self.errors[at].parent {
                    Some(parent) => at = parent,
                    None => break,
                }
            }
            if self.errors[at].parent.is_some() {
                return Err(error("E_CLASS_EXTENDS: an error class extends itself"));
            }
        }
        Ok(())
    }
    pub(super) fn named_error(
        &self,
        owner: usize,
        name: &str,
        unit: usize,
    ) -> Result<Option<Ty>, String> {
        let Some(class) = self.error_names.get(&(owner, name.to_owned())).copied() else {
            return Ok(None);
        };
        if owner != unit && !self.errors[class].public {
            return Err(error(format!("private class {name}")));
        }
        Ok(Some(Ty::ErrorClass(class)))
    }
    pub(super) fn error_class_names(&self) -> Vec<String> {
        self.errors.iter().map(|class| class.name.clone()).collect()
    }
    /// Whether every `from` is a `to`.
    pub(super) fn error_widens(&self, from: Ty, to: Ty) -> bool {
        let Ty::ErrorClass(mut class) = from else {
            return false;
        };
        loop {
            if to == Ty::ErrorClass(class) {
                return true;
            }
            match self.errors[class].parent {
                Some(parent) => class = parent,
                None => return to == Ty::Error,
            }
        }
    }
}

impl Checker<'_> {
    pub(super) fn new_error(
        &mut self,
        class: usize,
        arguments: &[Expr],
    ) -> Result<TypedValue, String> {
        if !arguments.is_empty() {
            return Err(error(
                "E_ERROR_CLASS: the constructor of an error class takes no arguments yet",
            ));
        }
        self.uses_text = true;
        Ok(TypedValue::owned(
            Ty::ErrorClass(class),
            Value::Product(
                ERROR_SCHEMA,
                vec![Value::Int(identity(class)), Value::Text(String::new())],
            ),
        ))
    }
    /// `code` without the class.
    pub(super) fn error_code(value: Value) -> Value {
        Value::Binary(
            Binary::BitAnd,
            Box::new(value),
            Box::new(Value::Int(CODE_MASK)),
        )
    }
    /// Whether the caught error `name` is a `ty`.
    pub(super) fn is_error(
        &mut self,
        scope: &mut Scope,
        name: &str,
        ty: &TypeSyntax,
    ) -> Result<TypedValue, String> {
        let selected = self.declarations.resolve_type(self.signature.unit, ty)?;
        if !matches!(selected, Ty::ErrorClass(_)) {
            return Err(error(
                "E_CATCH_TYPE: a catch clause names Error or one of its subclasses",
            ));
        }
        let failure = Self::local(scope, name)?.index;
        let test = (0..self.declarations.errors.len())
            .filter(|class| {
                self.declarations
                    .error_widens(Ty::ErrorClass(*class), selected)
            })
            .map(|class| {
                Value::Binary(
                    Binary::Eq,
                    Box::new(Value::Field(
                        (ERROR_SCHEMA - 1) as usize,
                        0,
                        Box::new(Value::Local(failure)),
                    )),
                    Box::new(Value::Int(identity(class))),
                )
            })
            .reduce(|left, right| Value::Binary(Binary::Or, Box::new(left), Box::new(right)))
            .expect("a class is its own subclass");
        Ok(TypedValue::plain(Ty::Bool, test))
    }
    /// The caught error `name`, as the type its clause tested.
    pub(super) fn caught(
        &mut self,
        scope: &mut Scope,
        name: &str,
        ty: Option<&TypeSyntax>,
    ) -> Result<TypedValue, String> {
        let ty = match ty {
            Some(ty) => self.declarations.resolve_type(self.signature.unit, ty)?,
            None => Ty::Error,
        };
        let failure = self.consume(scope, name)?;
        Ok(TypedValue::owned(ty, failure.value))
    }
}
