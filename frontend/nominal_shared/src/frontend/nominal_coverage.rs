//! atto.tool-hooks.v1 coverage sites of one nominal source. Keys and positions
//! are those of atto-source.rs:
//!   function entry  `<name>/<arity>` or `<Class>.<name>/<arity>`
//!   statement       `<fn>/site/<n>`
//!   if / else arm   `<fn>/g<n>`
//!   missing else    `<fn>/coverage/<event>`
//! The parser numbers the sites and puts a `Stmt::Cover` where each one counts.
//! Without a plan it inserts nothing, so ordinary builds are unchanged.
use super::*;

pub struct CoverSite {
    pub kind: &'static str,
    pub function: String,
    pub key: String,
    pub line: usize,
    pub column: usize,
}

/// Words with no coverage lowering yet. A source that uses one is refused.
const REFUSED: &[&str] = &[
    "actor",
    "spawn",
    "task",
    "select",
    "susp",
    "suspends",
    "await",
    "readch",
    "writech",
    "Channel",
    "Stream",
    "HttpServer",
    "throw",
    "raise",
    "raise!",
    "try",
    "catch",
    "finally",
    "defer",
    "recover",
    "panic",
    "panic!",
    "trap",
    "trap!",
    "module",
    "import",
    "namespace",
    "rt",
    "mtd",
];

#[derive(Clone, Copy, Default)]
struct Ordinals {
    statement: usize,
    guard: usize,
    // Counted in check order: entry, a statement before its parts, an arm after
    // its body, a missing else after every arm.
    event: usize,
}

pub(super) struct Plan {
    /// Line and column of every token, counted from 1.
    positions: Vec<(usize, usize)>,
    sites: Vec<CoverSite>,
    pub(super) class: Option<String>,
    function: String,
    next: Ordinals,
    refused: Option<String>,
    /// The next `match` is the whole value of a `return`.
    returned_match: bool,
}

/// What to put back when the parser tries a second reading of the same tokens.
pub(super) struct Mark(usize, Ordinals, bool);

fn unsupported(what: &str) -> String {
    format!("E_COVERAGE_UNSUPPORTED: {what}")
}

impl Plan {
    fn new(source: &str, tokens: &[String], starts: &[usize]) -> Result<Self, String> {
        if let Some(word) = tokens.iter().find(|word| REFUSED.contains(&word.as_str())) {
            return Err(unsupported(&format!("'{word}' has no coverage lowering")));
        }
        let (mut line, mut column, mut from) = (1, 1, 0);
        let positions = starts
            .iter()
            .map(|&start| {
                for c in source[from..start].chars() {
                    (line, column) = if c == '\n' {
                        (line + 1, 1)
                    } else {
                        (line, column + 1)
                    };
                }
                from = start;
                (line, column)
            })
            .collect();
        Ok(Self {
            positions,
            sites: Vec::new(),
            class: None,
            function: String::new(),
            next: Ordinals::default(),
            refused: None,
            returned_match: false,
        })
    }
    fn hit(&mut self, kind: &'static str, key: String, token: usize) -> Stmt {
        self.next.event += 1;
        let (line, column) = self.positions.get(token).copied().unwrap_or((0, 0));
        self.sites.push(CoverSite {
            kind,
            function: self.function.clone(),
            key: format!("{}{key}", self.function),
            line,
            column,
        });
        // MAX_TOKENS bounds the number of sites.
        Stmt::Cover((self.sites.len() - 1) as u32)
    }
}

impl Parser {
    /// Starts a function whose name is at `token`, and counts its entry.
    pub(super) fn cover_entry(&mut self, name: &str, arity: usize, token: usize) -> Option<Stmt> {
        let plan = self.cover.as_mut()?;
        plan.function = match &plan.class {
            Some(class) => format!("{class}.{name}/{arity}"),
            None => format!("{name}/{arity}"),
        };
        plan.next = Ordinals::default();
        Some(plan.hit("function", String::new(), token))
    }
    /// Where the next statement is reported: `do if` and `do match` after `do`.
    pub(super) fn cover_head(&self) -> usize {
        let conditional = matches!(
            self.peek_at(self.at + 1),
            "if" | "ifnot" | "unless" | "match"
        );
        self.at + usize::from(self.peek() == "do" && conditional)
    }
    pub(super) fn cover_statement(&mut self, token: usize) -> Option<Stmt> {
        let plan = self.cover.as_mut()?;
        let key = format!("/site/{}", plan.next.statement);
        plan.next.statement += 1;
        let throws = self.tokens.get(token).is_some_and(|word| word == "throw!");
        Some(plan.hit(if throws { "error" } else { "region" }, key, token))
    }
    /// An expression statement is reported where its value is, but output at
    /// its `stdio`.
    pub(super) fn cover_expression(&mut self, start: usize) {
        if self.peek_at(start) == "stdio" {
            return;
        }
        let at = self.cover_condition(start);
        if let Some(plan) = self.cover.as_mut()
            && let (Some(site), Some(&position)) = (plan.sites.last_mut(), plan.positions.get(at))
        {
            (site.line, site.column) = position;
        }
    }
    /// Notes that a `return` begins at this token.
    pub(super) fn cover_return(&mut self) {
        let returned_match = self.peek() == "match";
        if let Some(plan) = self.cover.as_mut() {
            plan.returned_match = returned_match;
        }
    }
    /// A `match` uses one guard number, whatever its arms. The arms of a
    /// returned match count as statements; other value matches are refused.
    pub(super) fn cover_value_match(&mut self) {
        self.cover_guard();
        if let Some(plan) = self.cover.as_mut()
            && !std::mem::take(&mut plan.returned_match)
        {
            self.cover_refuse("'match' used inside an expression");
        }
    }
    pub(super) fn cover_value(
        &mut self,
        token: usize,
        parse: impl FnOnce(&mut Self) -> Result<Expr, String>,
    ) -> Result<Expr, String> {
        let site = self.cover_statement(token);
        let value = parse(self)?;
        Ok(match site {
            Some(Stmt::Cover(site)) => Expr::Cover(site, Box::new(value)),
            _ => value,
        })
    }
    /// Reserves an arm's number before its body is parsed. A loop condition
    /// uses one too, but has no arms.
    pub(super) fn cover_guard(&mut self) -> usize {
        self.cover.as_mut().map_or(0, |plan| {
            plan.next.guard += 1;
            plan.next.guard - 1
        })
    }
    /// Counts an arm. Its event comes after the events of its body.
    pub(super) fn cover_arm(&mut self, guard: usize, token: usize, body: &mut Vec<Stmt>) {
        if let Some(plan) = self.cover.as_mut() {
            let hit = plan.hit("branch", format!("/g{guard}"), token);
            body.insert(0, hit);
        }
    }
    pub(super) fn cover_missing_else(&mut self, token: usize) -> Vec<Stmt> {
        self.cover.as_mut().map_or_else(Vec::new, |plan| {
            vec![plan.hit("branch", format!("/coverage/{}", plan.next.event), token)]
        })
    }
    /// Where an `if` arm is reported: at its condition's outermost operator, or
    /// at the parenthesis around the whole condition. A negated arm is reported
    /// at its `ifnot` or `unless` instead.
    pub(super) fn cover_condition(&self, start: usize) -> usize {
        if self.peek_at(start) != "(" {
            return self.root;
        }
        let mut depth = 0;
        for at in start..self.at {
            match self.peek_at(at) {
                "(" => depth += 1,
                ")" => depth -= 1,
                _ => {}
            }
            if depth == 0 {
                return if at + 1 == self.at { start } else { self.root };
            }
        }
        self.root
    }
    fn peek_at(&self, at: usize) -> &str {
        self.tokens.get(at).map_or("", String::as_str)
    }
    /// Remembers a construct the plan cannot count.
    pub(super) fn cover_refuse(&mut self, what: &str) {
        if let Some(plan) = self.cover.as_mut() {
            plan.refused.get_or_insert_with(|| what.into());
        }
    }
    pub(super) fn cover_mark(&self) -> Option<Mark> {
        let plan = self.cover.as_ref()?;
        Some(Mark(plan.sites.len(), plan.next, plan.refused.is_some()))
    }
    pub(super) fn cover_rewind(&mut self, mark: Option<Mark>) {
        if let (Some(plan), Some(Mark(sites, next, refused))) = (self.cover.as_mut(), mark) {
            plan.sites.truncate(sites);
            plan.next = next;
            if !refused {
                plan.refused = None;
            }
        }
    }
}

/// The same program as `parse`, with an `Instruction::Cover` at every site.
pub fn parse_covered(source: &str) -> Result<(Program, Vec<CoverSite>), String> {
    let (tokens, starts) = lex_at(source)?;
    let mut parser = Parser::new(source, &[])?;
    if parser.tokens != tokens {
        return Err(unsupported("module declarations"));
    }
    parser.cover = Some(Plan::new(source, &tokens, &starts)?);
    let root = parser.unit_body(false, false)?;
    let plan = parser.cover.take().expect("the plan stays until here");
    if let Some(what) = plan.refused {
        return Err(unsupported(&what));
    }
    // The plain program has passed these checks, so a counter is in the way.
    let program = checked_root(root, &[], true, None)
        .map_err(|e| unsupported(&format!("no place for a counter: {e}")))?
        .ok_or_else(|| error("main is missing"))?;
    require_all(&program, &plan.sites)?;
    Ok((program, plan.sites))
}

/// A function that counts its entry must count all of its sites. Otherwise a
/// lost site would read as "never ran".
fn require_all(program: &Program, sites: &[CoverSite]) -> Result<(), String> {
    let mut placed = vec![false; sites.len()];
    for function in &program.functions {
        mark(&function.body, &mut placed);
    }
    let entered: HashSet<&str> = sites
        .iter()
        .zip(&placed)
        .filter(|(site, placed)| site.kind == "function" && **placed)
        .map(|(site, _)| site.function.as_str())
        .collect();
    let lost = sites
        .iter()
        .zip(&placed)
        .find(|(site, placed)| !**placed && entered.contains(site.function.as_str()));
    match lost {
        Some((site, _)) => Err(format!(
            "E_COVERAGE_INVENTORY: no counter for {} (compiler bug)",
            site.key
        )),
        None => Ok(()),
    }
}
/// The function-entry site of each function. Bodies that the compiler made
/// itself have none.
pub fn entry_sites(program: &Program, sites: &[CoverSite]) -> Vec<Option<usize>> {
    let entry = |instruction: &Instruction| match instruction {
        Instruction::Cover(site) if sites[*site as usize].kind == "function" => {
            Some(*site as usize)
        }
        _ => None,
    };
    let functions = program.functions.iter();
    functions
        .map(|function| function.body.iter().find_map(entry))
        .collect()
}
fn mark(code: &[Instruction], placed: &mut [bool]) {
    for instruction in code {
        match instruction {
            Instruction::Cover(site) => placed[*site as usize] = true,
            Instruction::Let(_, value) | Instruction::Return(Some(value)) => {
                let mut value = value;
                while let Value::Block(code, inner) = value {
                    mark(code, placed);
                    value = inner;
                }
            }
            Instruction::If(_, yes, no) | Instruction::Try(yes, _, no) => {
                mark(yes, placed);
                mark(no, placed);
            }
            Instruction::For(init, _, step, body, _) => {
                mark(init, placed);
                mark(step, placed);
                mark(body, placed);
            }
            Instruction::ForEach(_, _, _, _, body) | Instruction::Loop(body, _) => {
                mark(body, placed)
            }
            _ => {}
        }
    }
}
