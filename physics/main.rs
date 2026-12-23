mod kernel;
use kernel::*;
use std::io::{Read, Write};
const SIZE: usize = (16 + 6 * MAX) * 8;
fn get(buf: &[u8; SIZE], i: usize) -> f64 {
    let mut b = [0u8; 8];
    for j in 0..8 {
        b[j] = buf[8 * i + j];
    }
    f64::from_le_bytes(b)
}
fn put(buf: &mut [u8; SIZE], i: usize, x: f64) {
    let b = x.to_le_bytes();
    for j in 0..8 {
        buf[8 * i + j] = b[j];
    }
}
fn vector(buf: &[u8; SIZE], i: usize) -> V {
    V {
        x: get(buf, i),
        y: get(buf, i + 1),
        z: get(buf, i + 2),
    }
}
fn save(buf: &mut [u8; SIZE], i: usize, v: V) {
    put(buf, i, v.x);
    put(buf, i + 1, v.y);
    put(buf, i + 2, v.z);
}
fn main() {
    let mut buf = [0u8; SIZE];
    let mut input = std::io::stdin().lock();
    let mut output = std::io::stdout().lock();
    loop {
        if input.read_exact(&mut buf).is_err() {
            return;
        }
        let mut s = empty();
        s.n = get(&buf, 0) as usize;
        let steps = get(&buf, 1) as usize;
        if s.n < 1 || s.n > MAX / 3 || steps > 10000 {
            return;
        }
        let model = Model {
            radius: get(&buf, 2),
            wall: get(&buf, 3),
            target: get(&buf, 4),
        };
        for i in 0..3 * s.n {
            s.x[i] = vector(&buf, 16 + 6 * i);
            s.v[i] = vector(&buf, 19 + 6 * i);
        }
        let g = advance(&mut s, &model, steps);
        let reference = evaluate(
            &s,
            &Model {
                radius: 0.0,
                wall: model.wall,
                target: 0.0,
            },
        );
        let mut err = 0.0;
        for i in 0..3 * s.n {
            let a = g.f[i];
            let b = reference.f[i];
            err +=
                (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z);
            save(&mut buf, 16 + 6 * i, s.x[i]);
            let velocity_or_force = if get(&buf, 13) == 1.0 { a } else { s.v[i] };
            save(&mut buf, 19 + 6 * i, velocity_or_force);
        }
        put(&mut buf, 5, temperature(&s));
        put(&mut buf, 6, kinetic(&s));
        put(&mut buf, 7, g.energy);
        for i in 0..3 {
            put(&mut buf, 8 + i, g.counts[i] as f64);
        }
        put(&mut buf, 11, reference.energy);
        put(&mut buf, 12, (err / (3 * s.n) as f64).sqrt());
        if output.write_all(&buf).is_err() || output.flush().is_err() {
            return;
        }
    }
}
