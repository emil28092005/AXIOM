mod model;
use std::io::Write;
fn main() {
    let mut out = std::io::stdout().lock();
    let mut r = 0.25;
    for _n in 0..501 {
        for x in model::solve(r) {
            out.write_all(&x.to_le_bytes()).unwrap();
        }
        r += 0.01;
    }
    let mut x = 0.0;
    for _n in 0..801 {
        for y in model::radial(x) {
            out.write_all(&y.to_le_bytes()).unwrap();
        }
        x += 0.05;
    }
}
