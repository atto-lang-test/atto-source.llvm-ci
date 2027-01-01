//! Counter updates of the nominal planner, from atto-source.cranelift
//! `src/linked_native_core.rs`. No LLVM command asks for counters yet.
use cranelift_codegen::ir::condcodes::IntCC;
use cranelift_codegen::ir::{types, AtomicRmwOp, InstBuilder, MemFlagsData, Value};
use cranelift_frontend::FunctionBuilder;

/// Counters stop here (docs/TOOL_HOOKS_V1.md section 5).
const COVERAGE_MAX: i64 = u32::MAX as i64;

/// Adds one to counter `site` of the block at `base`.
pub(crate) fn count_hit(builder: &mut FunctionBuilder, base: Value, site: u32) {
    count_to(builder, base, site, COVERAGE_MAX);
}

/// As `count_hit`, for a counter that stops at `limit`.
pub(crate) fn count_to(builder: &mut FunctionBuilder, base: Value, site: u32, limit: i64) {
    let address = builder.ins().iadd_imm_s(base, i64::from(site) * 8);
    let flags = MemFlagsData::trusted();
    // Atomic, because a host may run the guest on several threads.
    // Adding 0 at the limit saturates without a branch.
    let count = builder.ins().atomic_load(types::I64, flags, address);
    let below = builder.ins().icmp_imm_u(IntCC::UnsignedLessThan, count, limit);
    let step = builder.ins().uextend(types::I64, below);
    builder
        .ins()
        .atomic_rmw(types::I64, flags, AtomicRmwOp::Add, address, step);
}
