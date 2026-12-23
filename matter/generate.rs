#[path = "native/potential.rt"]
mod potential;
use std::io::{self, Write};
fn main() -> io::Result<()> {
    let mut out = io::BufWriter::new(io::stdout().lock());
    for sw in [false, true] {
        let mut s = 0.25;
        for _ in 0..potential::N {
            for v in potential::radial(s, sw) {
                out.write_all(&v.to_le_bytes())?;
            }
            s += potential::DS;
        }
    }
    out.flush()
}
