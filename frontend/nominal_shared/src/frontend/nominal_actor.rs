//! Nominal unary request contracts and scheduler-owned actor capability types.
//! No response mode is inferred from an ordinary handler's return declaration.
use super::*;

pub const MAIL_SCHEMA: i64 = (1 << 25) + 4;
pub const REQUEST_ERROR_SCHEMA: i64 = (1 << 25) + 5;
pub const REPLY_ERROR_SCHEMA: i64 = (1 << 25) + 6;
#[derive(Clone, Copy)]
pub struct ActorValueShape {
    pub schema: i64,
    pub fields: u64,
    pub text_mask: u64,
    pub bool_mask: u64,
    pub kind: u32,
}
pub struct GenericActorSignature {
    pub message: usize,
    pub reply: Ty,
    pub payload_shape: ActorValueShape,
    pub reply_shape: ActorValueShape,
}
impl Declarations {
    pub(super) fn actor_index(&self, unit: usize, ty: &TypeSyntax) -> Result<usize, String> {
        if !ty.args.is_empty() {
            return Err(error("generic actor name"));
        }
        let (owner, name) = match ty.name.as_slice() {
            [name] => (unit, name),
            [module, name] => (
                *self.units[unit]
                    .imports
                    .get(module)
                    .ok_or_else(|| error("unknown actor module"))?,
                name,
            ),
            _ => return Err(error("actor name path")),
        };
        if owner != unit
            && !self.units[owner]
                .actors
                .iter()
                .any(|actor| actor.name == *name && actor.public)
        {
            return Err(error("private actor"));
        }
        self.actor_names
            .get(&(owner, name.clone()))
            .copied()
            .ok_or_else(|| error("unknown actor"))
    }
    pub(super) fn actor_value_shape(&self, ty: Ty) -> Result<ActorValueShape, String> {
        let kind = match ty {
            Ty::Int => 1,
            Ty::Bool => 2,
            Ty::Text => 3,
            Ty::Void => 5,
            Ty::Class(_) => 4,
            _ => {
                return Err(error(
                    "recursive actor transfer shape requires extended native profile",
                ));
            }
        };
        let mut shape = ActorValueShape {
            schema: 0,
            fields: 0,
            text_mask: 0,
            bool_mask: 0,
            kind,
        };
        if let Ty::Class(id) = ty {
            let flat = self.flat_shape(ty).ok_or_else(|| {
                error("actor payload/reply must be immutable flat Sendable record")
            })?;
            shape.schema = flat.schema;
            shape.fields = flat.fields;
            shape.text_mask = flat.text_mask;
            for (index, field) in self.classes[id].fields.iter().enumerate() {
                if field.ty == Ty::Bool {
                    shape.bool_mask |= 1 << index;
                }
            }
        }
        Ok(shape)
    }
}
impl Checker<'_> {
    pub(super) fn generic_spawn(
        &mut self,
        scope: &mut Scope,
        actor: &TypeSyntax,
        args: &[Expr],
    ) -> Result<TypedValue, String> {
        let id = self.declarations.actor_index(self.signature.unit, actor)?;
        if self.declarations.actors[id].generic.is_none() || !args.is_empty() {
            return Err(error(
                "native generic spawn requires verified stateless descriptor",
            ));
        }
        let _ = scope;
        Ok(self.cli_value(Ty::SpawnFuture(id), CliOp::ActorSpawn(id), vec![]))
    }
    pub(super) fn generic_stop(
        &mut self,
        scope: &mut Scope,
        actor: &Expr,
    ) -> Result<TypedValue, String> {
        let actor = self.expression(scope, actor)?;
        if !matches!(actor.ty, Ty::ActorRef(_)) {
            return Err(error("stop! requires ActorRef"));
        }
        Ok(self.cli_value(Ty::Void, CliOp::ActorStop, vec![actor.value]))
    }
    pub(super) fn generic_actor_method(
        &mut self,
        scope: &mut Scope,
        receiver: TypedValue,
        name: &str,
        args: &[Expr],
    ) -> Result<TypedValue, String> {
        match receiver.ty {
            Ty::ActorRef(actor) => {
                let contract = self.declarations.actors[actor]
                    .generic
                    .as_ref()
                    .ok_or_else(|| error("generic actor reference contract"))?;
                match name {
                    "request" => {
                        let [message] = args else {
                            return Err(error("actor request arity"));
                        };
                        let payload_type = Ty::Class(contract.message);
                        let reply = contract.reply;
                        let message = self
                            .expression_expected(scope, message, Some(payload_type))?
                            .expect(payload_type, true)?;
                        let Ty::Result(result) =
                            self.declarations.result_type(reply, Ty::RequestError)
                        else {
                            unreachable!()
                        };
                        Ok(self.cli_value(
                            Ty::RequestFuture(result),
                            CliOp::ActorRequest,
                            vec![receiver.value, message],
                        ))
                    }
                    "get_done" => {
                        if !args.is_empty() {
                            return Err(error("ActorRef.get_done arity"));
                        }
                        Ok(TypedValue::owned(Ty::DoneFuture, receiver.value))
                    }
                    _ => Err(error(
                        "ActorRef exposes request or get_done, no direct methods",
                    )),
                }
            }
            Ty::GenericMail(class) if name == "respond_with" => {
                let actor = self
                    .signature
                    .actor
                    .ok_or_else(|| error("reply capability outside receive"))?;
                let signature = &self.declarations.actors[actor];
                let contract = signature
                    .generic
                    .as_ref()
                    .ok_or_else(|| error("generic reply contract"))?;
                if signature.unary || contract.message != class || self.claimed_http {
                    return Err(error("duplicate or wrong-mode explicit reply"));
                }
                let [reply] = args else {
                    return Err(error("respond_with arity"));
                };
                let expected = contract.reply;
                let reply = self
                    .expression_expected(scope, reply, Some(expected))?
                    .expect(expected, expected.owner())?;
                self.claimed_http = true;
                let result = self.declarations.result_type(Ty::Void, Ty::ReplyError);
                let mail = Value::Field((MAIL_SCHEMA - 1) as usize, 0, Box::new(receiver.value));
                Ok(self.cli_value(
                    result,
                    CliOp::ActorStageReply(Declarations::sum_schema(result).unwrap()),
                    vec![mail, reply],
                ))
            }
            _ => Err(error("unknown actor capability method")),
        }
    }
    pub(super) fn generic_task(
        &mut self,
        scope: &Scope,
        ty: &TypeSyntax,
        body: &[Stmt],
    ) -> Result<TypedValue, String> {
        if !self.can_suspend() || self.state_guard.is_some() {
            return Err(error("task admission requires suspendable owner scope"));
        }
        let result = self.declarations.resolve_type(self.signature.unit, ty)?;
        let shape = self.declarations.actor_value_shape(result)?;
        let signature = Signature {
            name: "$task".into(),
            unit: self.signature.unit,
            owner: None,
            constructor: None,
            public: false,
            routine: false,
            suspends: true,
            actor: None,
            params: vec![],
            result,
            body: vec![],
        };
        let mut task_scope = scope
            .iter()
            .filter(|(_, binding)| {
                !binding.moved
                    && matches!(binding.ty, Ty::Int | Ty::Bool | Ty::Text | Ty::ActorRef(_))
            })
            .map(|(name, binding)| {
                let mut binding = binding.clone();
                binding.flavor = BindingFlavor::Read;
                binding.loan_root = None;
                (name.clone(), binding)
            })
            .collect::<Scope>();
        let mut inner = Checker {
            declarations: self.declarations,
            signature: &signature,
            locals: self.locals,
            local_types: self.local_types.clone(),
            uses_text: false,
            uses_arrays: false,
            uses_stdout: false,
            uses_process: false,
            uses_http: false,
            uses_cli: true,
            tail_initial_reads: 0,
            tasks: Vec::new(),
            task_base: self.task_base + self.tasks.len(),
            capture_limit: Some(self.locals),
            external_reads: HashSet::new(),
            uses_pop: false,
            uses_codepoints: false,
            uses_array_set: false,
            serve_callbacks: HashSet::new(),
            claimed_http: false,
            state_guard: None,
            actor_member_stack: vec![],
            member_effects: None,
            member_suspends: None,
            loop_depth: 0,
            temporary_loans: HashSet::new(),
            temporary_exclusive: HashSet::new(),
        };
        let (mut instructions, returned) = inner.statements(&mut task_scope, body)?;
        if !returned {
            if result != Ty::Void {
                return Err(error("task has no return on all paths"));
            }
            instructions.push(Instruction::Return(None));
        }
        if inner.uses_http || !inner.serve_callbacks.is_empty() {
            return Err(error("task HTTP host profile unavailable"));
        }
        let mut indexes = inner.external_reads.into_iter().collect::<Vec<_>>();
        indexes.sort_unstable();
        if indexes.len() > 64 {
            return Err(error("task capture limit"));
        }
        let captures = indexes
            .iter()
            .map(|index| (*index, self.local_types[*index]))
            .collect::<Vec<_>>();
        let mut actor_mask = 0u64;
        let mut text_mask = 0u64;
        for (bit, (index, ty)) in captures.iter().enumerate() {
            if matches!(ty, Ty::ActorRef(_)) {
                actor_mask |= 1 << bit;
            } else if *ty == Ty::Text {
                text_mask |= 1 << bit;
            }
            if self.capture_limit.is_some_and(|limit| *index < limit) {
                self.external_reads.insert(*index);
            }
        }
        self.uses_text |= inner.uses_text;
        self.uses_arrays |= inner.uses_arrays;
        self.uses_stdout |= inner.uses_stdout;
        self.uses_process |= inner.uses_process;
        self.uses_cli = true;
        self.uses_pop |= inner.uses_pop;
        self.uses_codepoints |= inner.uses_codepoints;
        self.uses_array_set |= inner.uses_array_set;
        self.tasks.extend(inner.tasks);
        let index = self.task_base + self.tasks.len();
        let function = Function {
            routine: false,
            suspends: true,
            actor: None,
            result,
            parameters: 0,
            locals: inner.locals,
            local_types: inner.local_types,
            body: instructions,
        };
        self.tasks.push(TaskSignature { function, captures });
        let Ty::Future(payload) = self.declarations.future_type(result) else {
            unreachable!()
        };
        Ok(TypedValue::owned(
            Ty::TaskFuture(payload),
            Value::TaskSpawn(
                index,
                shape,
                actor_mask,
                text_mask,
                indexes.into_iter().map(Value::Local).collect(),
            ),
        ))
    }
    pub(super) fn generic_await(&mut self, value: TypedValue) -> Result<TypedValue, String> {
        if value.access != Access::Own {
            return Err(error("await requires owned actor future"));
        }
        let (ty, op) = match value.ty {
            Ty::SpawnFuture(actor) => {
                return Ok(TypedValue::plain(Ty::ActorRef(actor), value.value));
            }
            Ty::RequestFuture(result) => (
                Ty::Result(result),
                CliOp::ActorAwaitRequest(Declarations::sum_schema(Ty::Result(result)).unwrap()),
            ),
            Ty::DoneFuture => (Ty::Void, CliOp::ActorAwaitDone),
            Ty::TaskFuture(payload) => (
                self.declarations.future_types.borrow()[payload],
                CliOp::TaskAwait,
            ),
            _ => return Err(error("actor future type")),
        };
        self.uses_cli = true;
        let pending = Value::Cli(op, vec![value.value]);
        let awaited = Value::Await(ty, Box::new(pending));
        Ok(if ty.owner() {
            TypedValue::owned(ty, awaited)
        } else {
            TypedValue::plain(ty, awaited)
        })
    }
}
