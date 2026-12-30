//! Typed directional process, file and SQLite provider operations. Provider
//! names come from authenticated compiler-owned namespace imports.
use super::*;

pub const IO_ERROR_SCHEMA: i64 = (1 << 25) + 1;
pub const DB_ERROR_SCHEMA: i64 = (1 << 25) + 2;
pub const SELECT_RESULT_SCHEMA: i64 = (1 << 25) + 3;
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub(super) enum Provider {
    Fs,
    Sqlite,
}
impl Provider {
    pub(super) fn ty(self, name: &str) -> Option<Ty> {
        match (self, name) {
            (Self::Fs, "TextTail") => Some(Ty::TextTail),
            (Self::Sqlite, "Connection") => Some(Ty::SqliteConnection),
            (Self::Sqlite, "Statement") => Some(Ty::SqliteStatement),
            (Self::Sqlite, "DbError") => Some(Ty::DbError),
            _ => None,
        }
    }
}
#[derive(Clone, Copy, Debug, Eq, PartialEq, Ord, PartialOrd)]
pub enum CliOp {
    ArgsCount,
    Arg,
    Stdin,
    TailOpen(i64),
    TailInitialCount,
    TailInitialAt,
    TailInitialRelease,
    TailClose(i64),
    Plan,
    PlanClose,
    Read(i64, i64),
    Select(i64, i64),
    Write(i64, bool),
    SqliteOpen(i64),
    Prepare(i64),
    BindText(i64),
    Step(i64),
    ColumnText(i64),
    StatementClose(i64),
    ConnectionClose(i64),
    ActorSpawn(usize),
    ActorRequest,
    ActorAwaitRequest(i64),
    ActorStageReply(i64),
    ActorStop,
    ActorAwaitDone,
    TaskAwait,
}
impl Ty {
    pub(super) fn cli_receiver(self) -> bool {
        matches!(
            self,
            Self::TextTail | Self::SqliteConnection | Self::SqliteStatement | Self::SelectPlan
        )
    }
}
impl Checker<'_> {
    pub(super) fn cli_value(&mut self, ty: Ty, op: CliOp, args: Vec<Value>) -> TypedValue {
        self.uses_cli = true;
        self.uses_text = true;
        if op == CliOp::TailInitialAt {
            self.tail_initial_reads += 1;
        }
        let value = Value::Cli(op, args);
        if ty.owner() {
            TypedValue::owned(ty, value)
        } else {
            TypedValue::plain(ty, value)
        }
    }
    pub(super) fn cli_line_type(&self) -> (Ty, i64, i64) {
        let option = self.declarations.option_type(Ty::Text);
        let result = self.declarations.result_type(option, Ty::IoError);
        (
            result,
            Declarations::sum_schema(result).unwrap(),
            Declarations::sum_schema(option).unwrap(),
        )
    }
    fn result(&self, ty: Ty, error: Ty) -> (Ty, i64) {
        let result = self.declarations.result_type(ty, error);
        (result, Declarations::sum_schema(result).unwrap())
    }
    fn cli_provider(&self, alias: &str) -> Option<Provider> {
        let unit = *self.declarations.units[self.signature.unit]
            .imports
            .get(alias)?;
        self.declarations.units[unit].provider
    }
    fn cli_args(
        &mut self,
        scope: &mut Scope,
        args: &[Expr],
        types: &[Ty],
    ) -> Result<Vec<Value>, String> {
        if args.len() != types.len() {
            return Err(error("provider operation arity"));
        }
        args.iter()
            .zip(types)
            .map(|(arg, ty)| {
                self.expression_expected(scope, arg, Some(*ty))?
                    .expect(*ty, false)
            })
            .collect()
    }
    fn cli_stream(&mut self, scope: &mut Scope, stream: &Expr) -> Result<Value, String> {
        let stream = self.expression(scope, stream)?;
        if !matches!(stream.ty, Ty::TextTail | Ty::LineStream) {
            return Err(error("read requires text line stream"));
        }
        Ok(stream.value)
    }
    pub(super) fn cli_read(
        &mut self,
        scope: &mut Scope,
        stream: &Expr,
    ) -> Result<TypedValue, String> {
        if !self.can_suspend() || self.state_guard.is_some() {
            return Err(error("readch requires suspendable callable"));
        }
        let stream = self.cli_stream(scope, stream)?;
        let (ty, result, option) = self.cli_line_type();
        let pending = self.cli_value(ty, CliOp::Read(result, option), vec![stream]);
        Ok(TypedValue::owned(
            ty,
            Value::Await(ty, Box::new(pending.value)),
        ))
    }
    pub(super) fn cli_select_plan(
        &mut self,
        scope: &mut Scope,
        plan: &Expr,
    ) -> Result<TypedValue, String> {
        if !self.can_suspend() || self.state_guard.is_some() {
            return Err(error("await select requires suspendable callable"));
        }
        let plan = self
            .expression(scope, plan)?
            .expect(Ty::SelectPlan, false)?;
        let (_, result, option) = self.cli_line_type();
        let pending = self.cli_value(Ty::SelectResult, CliOp::Select(result, option), vec![plan]);
        Ok(TypedValue::owned(
            Ty::SelectResult,
            Value::Await(Ty::SelectResult, Box::new(pending.value)),
        ))
    }
    pub(super) fn cli_select_static(
        &mut self,
        scope: &mut Scope,
        ty: &TypeSyntax,
        arms: &[(Expr, String, Expr)],
    ) -> Result<TypedValue, String> {
        if !self.can_suspend() || self.state_guard.is_some() {
            return Err(error("await select requires suspendable callable"));
        }
        let ty = self.declarations.resolve_type(self.signature.unit, ty)?;
        let (line, result, option) = self.cli_line_type();
        let mut streams = Vec::new();
        for (stream, _, _) in arms {
            streams.push(self.cli_stream(scope, stream)?);
        }
        let mut selected = Vec::new();
        let mut moved = scope.clone();
        self.temporary_loans.clear();
        self.temporary_exclusive.clear();
        for (_, name, arm) in arms {
            let mut arm_scope = scope.clone();
            let local = self.bind(
                &mut arm_scope,
                name.clone(),
                line,
                Access::Own,
                BindingFlavor::Read,
                None,
            )?;
            let value = self
                .expression_expected(&mut arm_scope, arm, Some(ty))?
                .expect(ty, ty.owner())?;
            selected.push((local, value));
            Self::merge_moves(&mut moved, &arm_scope);
            self.temporary_loans.clear();
            self.temporary_exclusive.clear();
        }
        Self::merge_moves(scope, &moved);
        self.uses_cli = true;
        self.uses_text = true;
        let value = Value::CliStaticSelect(result, option, streams, selected);
        Ok(if ty.owner() {
            TypedValue::owned(ty, value)
        } else {
            TypedValue::plain(ty, value)
        })
    }
    pub(super) fn cli_global(
        &mut self,
        scope: &mut Scope,
        callee: &Expr,
        args: &[Expr],
    ) -> Result<Option<TypedValue>, String> {
        let Expr::Member(receiver, name) = callee else {
            return Ok(None);
        };
        if let Expr::Name(alias) = receiver.as_ref() {
            if alias == "process" && matches!(name.as_str(), "args_count" | "arg") {
                let (ty, op, params): (_, _, &[_]) = if name == "args_count" {
                    (Ty::Int, CliOp::ArgsCount, &[])
                } else {
                    (Ty::Text, CliOp::Arg, &[Ty::Int])
                };
                let args = self.cli_args(scope, args, params)?;
                return Ok(Some(self.cli_value(ty, op, args)));
            }
            if alias == "SelectCase" && name == "read" {
                let [stream] = args else {
                    return Err(error("SelectCase.read arity"));
                };
                let stream = self.cli_stream(scope, stream)?;
                self.uses_cli = true;
                return Ok(Some(TypedValue::plain(Ty::SelectCase, stream)));
            }
            if alias == "SelectPlan" && name == "from_list" {
                let [Expr::List(cases)] = args else {
                    return Err(error("SelectPlan.from_list requires descriptor list"));
                };
                if cases.is_empty() || cases.len() > 32 {
                    return Err(error("select plan count"));
                }
                let mut cases_out = Vec::new();
                for case in cases {
                    cases_out.push(
                        self.expression(scope, case)?
                            .expect(Ty::SelectCase, false)?,
                    );
                }
                return Ok(Some(self.cli_value(Ty::SelectPlan, CliOp::Plan, cases_out)));
            }
            if let Some(provider) = self.cli_provider(alias) {
                let (ty, op, params): (_, _, &[_]) = match (provider, name.as_str()) {
                    (Provider::Fs, "open_text_tail") => {
                        let (ty, schema) = self.result(Ty::TextTail, Ty::IoError);
                        (ty, CliOp::TailOpen(schema), &[Ty::Text, Ty::Int])
                    }
                    (Provider::Sqlite, "open_readonly") => {
                        let (ty, schema) = self.result(Ty::SqliteConnection, Ty::DbError);
                        (ty, CliOp::SqliteOpen(schema), &[Ty::Text])
                    }
                    _ => return Err(error("unknown imported provider operation")),
                };
                let args = self.cli_args(scope, args, params)?;
                return Ok(Some(self.cli_value(ty, op, args)));
            }
        }
        if let Expr::Member(outer, endpoint) = receiver.as_ref()
            && matches!(outer.as_ref(), Expr::Name(alias) if alias == "stdio")
        {
            let channel = match endpoint.as_str() {
                "out" | "stdout" => 1,
                "err" | "stderr" => 2,
                "meta" => 3,
                _ => return Err(error("write requires directional output endpoint")),
            };
            if self.state_guard.is_some() {
                return Err(error("output cannot park in critical state loan"));
            }
            let newline = match name.as_str() {
                "write_line" => true,
                "write" => false,
                _ => return Err(error("output endpoint operation")),
            };
            let args = self.cli_args(scope, args, &[Ty::Text])?;
            return Ok(Some(self.cli_value(
                Ty::Void,
                CliOp::Write(channel, newline),
                args,
            )));
        }
        Ok(None)
    }
    pub(super) fn cli_method(
        &mut self,
        scope: &mut Scope,
        mut receiver: TypedValue,
        name: &str,
        args: &[Expr],
        previous_reads: &HashSet<usize>,
    ) -> Result<TypedValue, String> {
        let io = || Ty::IoError;
        let (ty, op, params, write): (_, _, &[_], _) = match (receiver.ty, name) {
            (Ty::TextTail, "initial_count") => (Ty::Int, CliOp::TailInitialCount, &[], false),
            (Ty::TextTail, "initial_at") => (Ty::Text, CliOp::TailInitialAt, &[Ty::Int], false),
            (Ty::TextTail, "release_initial") => (Ty::Void, CliOp::TailInitialRelease, &[], true),
            (Ty::TextTail, "close") => {
                let (ty, schema) = self.result(Ty::Bool, io());
                (ty, CliOp::TailClose(schema), &[], true)
            }
            (Ty::SelectPlan, "close") => (Ty::Void, CliOp::PlanClose, &[], true),
            (Ty::SqliteConnection, "prepare") => {
                let (ty, schema) = self.result(Ty::SqliteStatement, Ty::DbError);
                (ty, CliOp::Prepare(schema), &[Ty::Text], true)
            }
            (Ty::SqliteConnection, "close") => {
                let (ty, schema) = self.result(Ty::Bool, Ty::DbError);
                (ty, CliOp::ConnectionClose(schema), &[], true)
            }
            (Ty::SqliteStatement, "bind_text") => {
                let (ty, schema) = self.result(Ty::Bool, Ty::DbError);
                (ty, CliOp::BindText(schema), &[Ty::Int, Ty::Text], true)
            }
            (Ty::SqliteStatement, "step") => {
                let (ty, schema) = self.result(Ty::Bool, Ty::DbError);
                (ty, CliOp::Step(schema), &[], true)
            }
            (Ty::SqliteStatement, "column_text") => {
                let (ty, schema) = self.result(Ty::Text, Ty::DbError);
                (ty, CliOp::ColumnText(schema), &[Ty::Int], false)
            }
            (Ty::SqliteStatement, "close") => {
                let (ty, schema) = self.result(Ty::Bool, Ty::DbError);
                (ty, CliOp::StatementClose(schema), &[], true)
            }
            _ => return Err(error(format!("unknown provider method {name}"))),
        };
        let args = self.cli_args(scope, args, params)?;
        if write {
            receiver = self.acquire_write(scope, receiver, previous_reads)?;
        }
        let mut operands = vec![receiver.value];
        operands.extend(args);
        Ok(self.cli_value(ty, op, operands))
    }
}

// Each admitted snapshot row starts a fresh ephemeral generation. Reject a
// direct String escape through a loop-carried local; owned record/array
// publication must use its typed retained-storage path.
pub(super) fn rebinds_outer_text(
    code: &[Instruction],
    local_start: usize,
    local_types: &[Ty],
) -> bool {
    code.iter().any(|instruction| match instruction {
        Instruction::Set(index, _) => *index < local_start && local_types[*index] == Ty::Text,
        Instruction::If(_, yes, no) | Instruction::Try(yes, _, no) => {
            rebinds_outer_text(yes, local_start, local_types)
                || rebinds_outer_text(no, local_start, local_types)
        }
        Instruction::For(init, _, step, body, _) => {
            rebinds_outer_text(init, local_start, local_types)
                || rebinds_outer_text(step, local_start, local_types)
                || rebinds_outer_text(body, local_start, local_types)
        }
        Instruction::ForEach(_, _, _, _, body) | Instruction::Loop(body) => {
            rebinds_outer_text(body, local_start, local_types)
        }
        _ => false,
    })
}
