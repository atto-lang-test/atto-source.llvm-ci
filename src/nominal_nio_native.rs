//! Native provider calls for owned Bytes and asynchronous socket capabilities.
use super::*;
use crate::nominal_frontend::{BytesOp, NioOp, NIO_PAIR_SCHEMA};

macro_rules! nio_imports {
    ($($field:ident: $name:literal, $arity:literal;)+) => {
        pub(super) struct NioImports<T> {$(pub(super) $field: T,)+}
        impl NioImports<FuncId> {
            pub(super) fn declare(module: &mut IrModule) -> Result<Self, String> {
                Ok(Self { $($field: declare(module, $name, Linkage::Import, $arity, &[I32])?,)+ })
            }
            pub(super) fn references(&self, module: &mut IrModule, ctx: &mut cranelift_codegen::Context) -> NioImports<FuncRef> {
                NioImports { $($field: module.declare_func_in_func(self.$field, &mut ctx.func),)+ }
            }
        }
    };
}
nio_imports! {
    empty: "ores_source_bytes_empty", 1;
    from_string: "ores_source_bytes_from_string", 2;
    from_list: "ores_source_bytes_from_list", 3;
    join: "ores_source_bytes_join", 3;
    take: "ores_source_bytes_take", 2;
    size: "ores_source_bytes_size", 2;
    at: "ores_source_bytes_byte_at", 3;
    index_of: "ores_source_bytes_index_of", 4;
    slice: "ores_source_bytes_slice", 4;
    concat: "ores_source_bytes_concat", 3;
    equals: "ores_source_bytes_equals", 3;
    copy: "ores_source_bytes_copy", 2;
    close_bytes: "ores_source_bytes_close", 1;
    listen: "ores_source_cli_net_listen", 3;
    listen_result: "ores_source_cli_net_listen_result", 2;
    local_port: "ores_source_cli_net_local_port", 2;
    local_port_result: "ores_source_cli_net_local_port_result", 2;
    accept: "ores_source_cli_net_accept", 2;
    accept_result: "ores_source_cli_net_accept_result", 2;
    split: "ores_source_cli_net_split", 4;
    read: "ores_source_cli_net_read", 3;
    read_result: "ores_source_cli_net_read_result", 2;
    write: "ores_source_cli_net_write", 3;
    write_result: "ores_source_cli_net_write_result", 1;
    close: "ores_source_cli_net_close", 2;
    close_result: "ores_source_cli_net_close_result", 1;
    sleep: "ores_source_cli_sleep", 2;
    sleep_result: "ores_source_cli_sleep_result", 1;
    task_spawn: "ores_source_cli_task_spawn_v3", 14;
    task_discard: "ores_source_cli_task_discard_result", 1;
}
impl Lower<'_, '_> {
    pub(super) fn bytes_operation(
        &mut self,
        op: BytesOp,
        release: u64,
        args: Vec<Value>,
    ) -> Result<Value, String> {
        let imports = self.imports.nio.as_ref().ok_or("E_NIO_RUNTIME")?;
        let function = match op {
            BytesOp::Empty => imports.empty,
            BytesOp::FromString => imports.from_string,
            BytesOp::Take => imports.take,
            BytesOp::FromList | BytesOp::Join => {
                let function = if op == BytesOp::FromList {
                    imports.from_list
                } else {
                    imports.join
                };
                let count = constant(self.builder, args.len() as i64);
                let ptr = if args.is_empty() {
                    constant(self.builder, 0)
                } else {
                    self.cli_stack_values(&args)
                };
                return Ok(self.http_out(function, vec![ptr, count]));
            }
            BytesOp::Size => imports.size,
            BytesOp::At => imports.at,
            BytesOp::IndexOf => imports.index_of,
            BytesOp::Slice => imports.slice,
            BytesOp::Concat => imports.concat,
            BytesOp::Equals => imports.equals,
            BytesOp::Copy => imports.copy,
            BytesOp::Close => {
                let status = call(self.builder, imports.close_bytes, &args);
                self.cli_success(status);
                return Ok(constant(self.builder, 0));
            }
        };
        let close = imports.close_bytes;
        let value = self.http_out(function, args.clone());
        for (index, argument) in args.into_iter().enumerate() {
            if release & (1 << index) != 0 {
                let status = call(self.builder, close, &[argument]);
                self.cli_success(status);
            }
        }
        Ok(value)
    }
    pub(super) fn nio_operation(&mut self, op: NioOp, args: Vec<Value>) -> Result<Value, String> {
        if op != NioOp::Split {
            return Err("E_NIO_OPERATION_REQUIRES_CONTINUATION".into());
        }
        let [conn] = args.as_slice() else {
            return Err("E_NIO_SPLIT_ARITY".into());
        };
        let function = self.imports.nio.as_ref().ok_or("E_NIO_RUNTIME")?.split;
        let reader = self.cli_stack(1);
        let writer = self.cli_stack(1);
        let error = self.cli_stack(2);
        let status = call(self.builder, function, &[*conn, reader, writer, error]);
        self.http_status(status);
        let reader = self.builder.ins().load(I64, MemFlagsData::new(), reader, 0);
        let writer = self.builder.ins().load(I64, MemFlagsData::new(), writer, 0);
        self.allocate_record(NIO_PAIR_SCHEMA, 0, &[reader, writer])
    }
}
