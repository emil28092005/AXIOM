mod levels;
use levels::{N, V};
use std::io::{Read, Write};
fn main() {
    let mut input = std::io::stdin().lock();
    let mut out = std::io::BufWriter::new(std::io::stdout().lock());
    let mut potential = [0.0; N];
    let mut u = [0.0; N];
    for x in &mut potential {
        let mut data = [0u8; 8];
        input.read_exact(&mut data).unwrap();
        *x = f64::from_le_bytes(data);
    }
    for isotope in 0..3 {
        for level in 0..V {
            let e = levels::solve(&potential, isotope, level, &mut u);
            out.write_all(&e.to_le_bytes()).unwrap();
            for value in &u {
                out.write_all(&value.to_le_bytes()).unwrap();
            }
        }
    }
    out.flush().unwrap();
}
