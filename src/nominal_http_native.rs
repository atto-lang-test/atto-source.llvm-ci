//! Lower typed HTTP capability operations to the shared source runtime ABI.
use super::*;
use crate::nominal_frontend::HttpOp;
use std::collections::{BTreeMap, BTreeSet};

#[derive(Clone, Copy)]
struct Binding<T> {
    function: T,
    output: bool,
}
pub(super) struct HttpImports<T> {
    operations: BTreeMap<HttpOp, Binding<T>>,
    pub(super) root_storage: T,
    pub(super) root_set_exit_code: T,
    pub(super) root_parent_storage: T,
    pub(super) serve: T,
    pub(super) request_begin: T,
    pub(super) request_end: T,
    pub(super) accept: T,
    pub(super) accept_result: T,
    pub(super) shutdown: T,
    pub(super) shutdown_result: T,
    pub(super) println: T,
    pub(super) log: T,
    pub(super) actor_println: T,
    pub(super) actor_log: T,
    pub(super) actor_println_result: T,
    pub(super) println_result: T,
    pub(super) await_future: T,
    pub(super) take_void: T,
    pub(super) take_string: T,
    pub(super) take_bytes: T,
    pub(super) byte_count: T,
    pub(super) unary_return: T,
    pub(super) actor_request: T,
    pub(super) frame_push: T,
    pub(super) frame_pop: T,
    pub(super) frame_store_string: T,
    pub(super) frame_load_string: T,
    pub(super) actor_store: T,
    pub(super) actor_load: T,
    pub(super) timer_suspend: T,
    pub(super) cooperate_suspend: T,
    pub(super) state_init_scalar: T,
    pub(super) state_init_text: T,
}

fn operation_spec(op: HttpOp) -> Option<(&'static str, usize, bool)> {
    use HttpOp::*;
    Some(match op {
        Handler => ("ores_source_http_handler", 1, true),
        HandlerPooled => ("ores_source_http_handler_pooled", 2, true),
        HandlerDispatch => ("ores_source_http_handler_dispatch", 2, false),
        HandlerIsolated => ("ores_source_http_handler_isolated", 1, true),
        HandlerCreated => ("ores_source_http_handler_created", 1, true),
        HandlerReused => ("ores_source_http_handler_reused", 1, true),
        Listen => ("ores_source_http_listen", 5, true),
        ServerPort => ("ores_source_http_server_port", 1, true),
        ServerActive => ("ores_source_http_server_active", 1, true),
        ServerAccepted => ("ores_source_http_server_accepted", 1, true),
        ServerRejected => ("ores_source_http_server_rejected", 1, true),
        ServerCompleted => ("ores_source_http_server_completed", 1, true),
        ServerPeakActive => ("ores_source_http_server_peak_active", 1, true),
        Claim => ("ores_source_http_actor_claim", 1, true),
        UnaryResponse => ("ores_source_http_unary_response", 3, true),
        ActorEnd => ("ores_source_http_actor_end", 0, false),
        StateReadScalar => ("ores_actor_i64_heap_field_try_read", 4, true),
        StateReadText => ("ores_actor_i64_heap_string_field_try_read", 4, true),
        StateWriteScalar => ("ores_actor_i64_heap_field_try_write", 5, false),
        StateWriteText => ("ores_actor_i64_heap_string_field_try_write", 5, false),
        Method => ("ores_source_http_exchange_method", 1, true),
        Target => ("ores_source_http_exchange_target", 1, true),
        OperationId => ("ores_source_http_exchange_operation_id", 1, true),
        RequestId => ("ores_source_http_exchange_request_id", 1, true),
        ServerTiming => ("ores_source_http_exchange_server_timing", 1, true),
        AdmittedNs => ("ores_source_http_exchange_admitted_ns", 1, true),
        MoveToClaimNs => ("ores_source_http_exchange_move_to_claim_ns", 1, true),
        HttpQueuedNs => ("ores_source_http_exchange_http_queued_ns", 1, true),
        AcceptReadyNs => ("ores_source_http_exchange_accept_ready_ns", 1, true),
        PipelineId => ("ores_source_http_exchange_pipeline_id", 1, true),
        ContractId => ("ores_source_http_exchange_contract_id", 1, true),
        PathSize => ("ores_source_http_exchange_path_size", 1, true),
        PathAt => ("ores_source_http_exchange_path_at", 2, true),
        CanRespond => ("ores_source_http_exchange_can_respond", 1, true),
        Param => ("ores_source_http_exchange_param", 2, true),
        ParamAt => ("ores_source_http_exchange_param_at", 3, true),
        ParamSize => ("ores_source_http_exchange_param_size", 2, true),
        Query => ("ores_source_http_exchange_query", 2, true),
        Header => ("ores_source_http_exchange_header", 2, true),
        Cookie => ("ores_source_http_exchange_cookie", 2, true),
        SetRoute => ("ores_source_http_exchange_set_route", 4, false),
        AddParam => ("ores_source_http_exchange_add_param", 3, false),
        SetHeader => ("ores_source_http_exchange_set_header", 3, false),
        Respond => ("ores_source_http_exchange_respond", 4, true),
        BodyText => ("ores_source_http_exchange_body_text", 1, true),
        Start => ("ores_source_http_exchange_start", 3, true),
        ReadChunk => ("ores_source_http_exchange_read_chunk", 2, true),
        WriteBytes => ("ores_source_http_exchange_write_bytes", 3, true),
        FutureDiscard => ("ores_source_http_future_discard", 1, false),
        WriteText => ("ores_source_http_exchange_write_text", 2, true),
        Finish => ("ores_source_http_exchange_finish", 1, true),
        Abort => ("ores_source_http_exchange_abort", 1, false),
        Shutdown => ("ores_source_http_server_shutdown_future", 2, true),
        MailValue | Accept | Sleep | Cooperate => return None,
    })
}
impl HttpImports<FuncId> {
    pub(super) fn declare(module: &mut IrModule, used: &BTreeSet<HttpOp>) -> Result<Self, String> {
        let mut state_init_signature = module.make_signature();
        state_init_signature
            .params
            .extend([I64, I64, I64, I64, I64, I32].map(AbiParam::new));
        state_init_signature.returns.push(AbiParam::new(I32));
        let state_init_scalar = module
            .declare_function(
                "ores_actor_i64_heap_field_try_init",
                Linkage::Import,
                &state_init_signature,
            )
            .map_err(|error| error.to_string())?;
        let state_init_text = module
            .declare_function(
                "ores_actor_i64_heap_string_field_try_init",
                Linkage::Import,
                &state_init_signature,
            )
            .map_err(|error| error.to_string())?;
        let mut import = |name, count| super::declare(module, name, Linkage::Import, count, &[I32]);
        let mut operations = BTreeMap::new();
        for op in used {
            if let Some((name, arity, output)) = operation_spec(*op) {
                operations.insert(
                    *op,
                    Binding {
                        function: import(name, arity + usize::from(output))?,
                        output,
                    },
                );
            }
        }
        Ok(Self {
            operations,
            root_storage: import("ores_source_http_root_storage", 4)?,
            root_set_exit_code: import("ores_source_http_root_set_exit_code", 1)?,
            root_parent_storage: import("ores_source_http_root_parent_storage", 4)?,
            serve: import("ores_source_http_server_serve", 6)?,
            request_begin: import("ores_source_http_root_request_begin", 1)?,
            request_end: import("ores_source_http_root_request_end", 1)?,
            accept: import("ores_source_http_server_accept", 2)?,
            accept_result: import("ores_source_http_accept_result", 2)?,
            shutdown: import("ores_source_http_server_shutdown", 3)?,
            shutdown_result: import("ores_source_http_shutdown_result", 1)?,
            println: import("ores_source_http_root_println", 2)?,
            log: import("ores_source_http_root_log", 2)?,
            actor_println: import("ores_source_http_actor_println", 2)?,
            actor_log: import("ores_source_http_actor_log", 2)?,
            actor_println_result: import("ores_source_http_actor_println_result", 0)?,
            println_result: import("ores_source_http_root_println_result", 0)?,
            await_future: import("ores_source_http_future_await", 2)?,
            take_void: import("ores_source_http_future_take_void", 1)?,
            take_string: import("ores_source_http_future_take_string", 2)?,
            take_bytes: import("ores_source_http_future_take_bytes", 4)?,
            byte_count: import("ores_source_http_future_byte_count", 2)?,
            unary_return: import("ores_source_http_unary_return", 1)?,
            actor_request: import("ores_source_http_actor_request", 1)?,
            frame_push: import("oreslang_source_actor_frame_push", 0)?,
            frame_pop: import("oreslang_source_actor_frame_pop", 0)?,
            frame_store_string: import("oreslang_source_actor_frame_store_string", 1)?,
            frame_load_string: import("oreslang_source_actor_frame_load_string", 1)?,
            actor_store: import("oreslang_source_actor_frame_http_store_local", 2)?,
            actor_load: import("oreslang_source_actor_frame_http_load_local", 2)?,
            timer_suspend: import("oreslang_source_actor_frame_http_suspend_timer", 2)?,
            cooperate_suspend: import("oreslang_source_actor_frame_http_suspend_cooperate", 1)?,
            state_init_scalar,
            state_init_text,
        })
    }
    pub(super) fn references(
        &self,
        module: &mut IrModule,
        ctx: &mut cranelift_codegen::Context,
    ) -> HttpImports<FuncRef> {
        let mut reference = |id| module.declare_func_in_func(id, &mut ctx.func);
        HttpImports {
            operations: self
                .operations
                .iter()
                .map(|(op, binding)| {
                    (
                        *op,
                        Binding {
                            function: reference(binding.function),
                            output: binding.output,
                        },
                    )
                })
                .collect(),
            root_storage: reference(self.root_storage),
            root_set_exit_code: reference(self.root_set_exit_code),
            root_parent_storage: reference(self.root_parent_storage),
            serve: reference(self.serve),
            request_begin: reference(self.request_begin),
            request_end: reference(self.request_end),
            accept: reference(self.accept),
            accept_result: reference(self.accept_result),
            shutdown: reference(self.shutdown),
            shutdown_result: reference(self.shutdown_result),
            println: reference(self.println),
            log: reference(self.log),
            actor_println: reference(self.actor_println),
            actor_log: reference(self.actor_log),
            actor_println_result: reference(self.actor_println_result),
            println_result: reference(self.println_result),
            await_future: reference(self.await_future),
            take_void: reference(self.take_void),
            take_string: reference(self.take_string),
            take_bytes: reference(self.take_bytes),
            byte_count: reference(self.byte_count),
            unary_return: reference(self.unary_return),
            actor_request: reference(self.actor_request),
            frame_push: reference(self.frame_push),
            frame_pop: reference(self.frame_pop),
            frame_store_string: reference(self.frame_store_string),
            frame_load_string: reference(self.frame_load_string),
            actor_store: reference(self.actor_store),
            actor_load: reference(self.actor_load),
            timer_suspend: reference(self.timer_suspend),
            cooperate_suspend: reference(self.cooperate_suspend),
            state_init_scalar: reference(self.state_init_scalar),
            state_init_text: reference(self.state_init_text),
        }
    }
}
impl Lower<'_, '_> {
    pub(super) fn http_status(&mut self, status: Value) {
        // Shared ABI: 2 is a recoverable provider exception; 1 success;
        // authority/cancellation/invariant rejection follows the failure path.
        let thrown = self.builder.ins().icmp_imm_s(IntCC::Equal, status, 2);
        let normal = self.builder.create_block();
        self.builder
            .ins()
            .brif(thrown, self.exception, &[], normal, &[]);
        self.builder.switch_to_block(normal);
        self.builder.seal_block(normal);
        let success = self.builder.ins().icmp_imm_s(IntCC::Equal, status, 1);
        guard(self.builder, success, self.fail);
    }
    pub(super) fn http_out(&mut self, function: FuncRef, mut args: Vec<Value>) -> Value {
        let slot = self.builder.create_sized_stack_slot(StackSlotData::new(
            StackSlotKind::ExplicitSlot,
            8,
            3,
        ));
        let address = self.builder.ins().stack_addr(I64, slot, 0);
        args.push(address);
        let status = call(self.builder, function, &args);
        self.http_status(status);
        self.builder
            .ins()
            .load(I64, MemFlagsData::new(), address, 0)
    }
    // Runtime transport copies staged bytes before returning. These buffers
    // never become source references and cannot survive a continuation.
    const BYTE_CHUNK_LIMIT: i64 = 65536;

    fn byte_buffer(&mut self, count: Value) -> Value {
        let admitted = self.builder.ins().icmp_imm_s(
            IntCC::UnsignedLessThanOrEqual,
            count,
            Self::BYTE_CHUNK_LIMIT,
        );
        guard(self.builder, admitted, self.fail);
        let slot = self.builder.create_sized_stack_slot(StackSlotData::new(
            StackSlotKind::ExplicitSlot,
            Self::BYTE_CHUNK_LIMIT as u32,
            3,
        ));
        self.builder.ins().stack_addr(I64, slot, 0)
    }

    fn http_byte_buffer(&mut self, array: Value) -> Result<(Value, Value), String> {
        let count = self.array_size(array)?;
        let buffer = self.byte_buffer(count);
        let header = self.builder.create_block();
        let body = self.builder.create_block();
        let done = self.builder.create_block();
        self.builder.append_block_param(header, I64);
        let zero = constant(self.builder, 0);
        self.builder.ins().jump(header, &[BlockArg::Value(zero)]);
        self.builder.switch_to_block(header);
        let index = self.builder.block_params(header)[0];
        let remaining = self
            .builder
            .ins()
            .icmp(IntCC::UnsignedLessThan, index, count);
        self.builder.ins().brif(remaining, body, &[], done, &[]);
        self.builder.switch_to_block(body);
        self.builder.seal_block(body);
        let element = self.array_read(array, index)?;
        let valid = self
            .builder
            .ins()
            .icmp_imm_s(IntCC::UnsignedLessThanOrEqual, element, 255);
        guard(self.builder, valid, self.fail);
        let byte = self.builder.ins().ireduce(types::I8, element);
        let address = self.builder.ins().iadd(buffer, index);
        self.builder
            .ins()
            .store(MemFlagsData::new(), byte, address, 0);
        let next = self.builder.ins().iadd_imm_s(index, 1);
        self.builder.ins().jump(header, &[BlockArg::Value(next)]);
        self.builder.seal_block(header);
        self.builder.switch_to_block(done);
        self.builder.seal_block(done);
        Ok((buffer, count))
    }

    pub(super) fn http_take_bytes(&mut self, future: Value) -> Result<Value, String> {
        let http = self.imports.http.as_ref().ok_or("E_HTTP_ACTOR_RUNTIME")?;
        let count_callback = http.byte_count;
        let take_callback = http.take_bytes;
        let count = self.http_out(count_callback, vec![future]);
        let buffer = self.byte_buffer(count);
        let capacity = constant(self.builder, Self::BYTE_CHUNK_LIMIT);
        let written = self.http_out(take_callback, vec![future, buffer, capacity]);
        let exact = self.builder.ins().icmp(IntCC::Equal, count, written);
        guard(self.builder, exact, self.fail);
        let array = self.array_allocate(&[])?;
        let (region, token) = self.writable_array(array)?;
        let add = self
            .imports
            .arrays
            .as_ref()
            .ok_or("E_NOMINAL_ARRAY_ABI")?
            .add;
        let header = self.builder.create_block();
        let body = self.builder.create_block();
        let done = self.builder.create_block();
        self.builder.append_block_param(header, I64);
        let zero = constant(self.builder, 0);
        self.builder.ins().jump(header, &[BlockArg::Value(zero)]);
        self.builder.switch_to_block(header);
        let index = self.builder.block_params(header)[0];
        let remaining = self
            .builder
            .ins()
            .icmp(IntCC::UnsignedLessThan, index, count);
        self.builder.ins().brif(remaining, body, &[], done, &[]);
        self.builder.switch_to_block(body);
        self.builder.seal_block(body);
        let address = self.builder.ins().iadd(buffer, index);
        let byte = self
            .builder
            .ins()
            .load(types::I8, MemFlagsData::new(), address, 0);
        let element = self.builder.ins().uextend(I64, byte);
        let status = call(self.builder, add, &[region, token, element]);
        zero_guard(self.builder, status, self.fail);
        let next = self.builder.ins().iadd_imm_s(index, 1);
        self.builder.ins().jump(header, &[BlockArg::Value(next)]);
        self.builder.seal_block(header);
        self.builder.switch_to_block(done);
        self.builder.seal_block(done);
        Ok(array)
    }

    pub(super) fn http_operation(
        &mut self,
        op: HttpOp,
        operands: &[Guest],
    ) -> Result<Value, String> {
        let mut args = if matches!(
            op,
            HttpOp::StateReadScalar
                | HttpOp::StateReadText
                | HttpOp::StateWriteScalar
                | HttpOp::StateWriteText
        ) {
            self.actor_heap
                .ok_or("E_HTTP_ACTOR_STATE_CONTEXT")?
                .to_vec()
        } else {
            Vec::new()
        };
        for operand in operands {
            args.push(self.expression(operand)?);
        }
        if op == HttpOp::MailValue {
            return args
                .first()
                .copied()
                .ok_or_else(|| "E_HTTP_MAIL_VALUE".into());
        }
        if op == HttpOp::WriteBytes {
            let [exchange, array] = args.as_slice() else {
                return Err("E_HTTP_WRITE_BYTES_ARITY".into());
            };
            let (buffer, count) = self.http_byte_buffer(*array)?;
            args = vec![*exchange, buffer, count];
        }
        let binding = self
            .imports
            .http
            .as_ref()
            .and_then(|http| http.operations.get(&op))
            .copied()
            .ok_or_else(|| format!("E_HTTP_OPERATION_REQUIRES_CONTINUATION {op:?}"))?;
        if binding.output {
            Ok(self.http_out(binding.function, args))
        } else {
            let status = call(self.builder, binding.function, &args);
            self.http_status(status);
            Ok(constant(self.builder, 0))
        }
    }
}
