#[path="potential.rt"]
mod potential;
use std::io::{self,Write};
fn main() -> io::Result<()> {
    let mut out = io::BufWriter::new(io::stdout().lock());
    for r in 0..potential::N {
        out.write_all(&potential::value(r as f64).to_le_bytes())?;
    }
    out.flush()
}
