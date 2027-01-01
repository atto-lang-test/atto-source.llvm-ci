//! Used by build scripts only: writes the table of shared library files that a
//! program can import, `OUT_DIR/shared_units.rs`. atto-source.llvm has a copy.
use std::path::{Path, PathBuf};
use std::{env, fs};

/// `repository` is the folder that holds vendor/atto-stdlib/lock.json. The lock
/// has one `"source"` and one `"output"` line per file, in this order.
pub fn write(repository: &Path) {
    let root = repository.canonicalize().expect("repository folder");
    let lock = root.join("vendor/atto-stdlib/lock.json");
    println!("cargo:rerun-if-changed={}", lock.display());
    let text = fs::read_to_string(&lock).expect("read the shared library lock");
    let mut units = Vec::new();
    let mut name = None;
    for line in text.lines() {
        if let Some(source) = field(line, "source") {
            let unit = source
                .strip_prefix("stdlib/")
                .and_then(|unit| unit.strip_suffix(".atto"));
            name = Some(unit.expect("a stdlib/*.atto source").to_owned());
        } else if let Some(output) = field(line, "output") {
            let path = root.join(output);
            println!("cargo:rerun-if-changed={}", path.display());
            units.push((name.take().expect("source before output"), path));
        }
    }
    assert!(!units.is_empty(), "no files in {}", lock.display());
    units.sort();
    let mut table = format!("static SHARED_UNITS: [(&str, &str); {}] = [\n", units.len());
    for (name, path) in units {
        table += &format!("    ({name:?}, include_str!({path:?})),\n");
    }
    table += "];\n";
    let out = PathBuf::from(env::var_os("OUT_DIR").expect("OUT_DIR")).join("shared_units.rs");
    fs::write(out, table).expect("write the table of shared files");
}

fn field(line: &str, name: &str) -> Option<String> {
    let rest = line.trim().strip_prefix(&format!("\"{name}\": \""))?;
    Some(rest.trim_end_matches([',', '"']).to_owned())
}
