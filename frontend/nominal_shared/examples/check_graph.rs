//! Check the actual nominal package graph without emitting backend code.
use atto_nominal_source::parse_file;
use std::path::Path;

fn main() {
    let mut failed = false;
    for path in std::env::args_os().skip(1) {
        let source = Path::new(&path);
        match parse_file(source) {
            Ok(program) => println!(
                "ATTO_NOMINAL_GRAPH_CHECK_PASS source={} functions={} actors={} http={} root_suspends={}",
                source.display(), program.functions.len(), program.actors.len(),
                program.uses_http, program.root_suspends
            ),
            Err(error) => {
                eprintln!("{}: {error}", source.display());
                failed = true;
            }
        }
    }
    if failed {
        std::process::exit(1);
    }
}
