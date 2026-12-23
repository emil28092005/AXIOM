// Atomic units: distances in a0, energies in Eh. Real, normalized orbitals.
pub const BOHR: f64 = 0.529177210903;
pub const EV: f64 = 27.211386245988;
const PI: f64 = 3.141592653589793;
const A: [f64; 3] = [3.42525091, 0.62391373, 0.16885540];
const D: [f64; 3] = [0.15432897, 0.53532814, 0.44463454];

// Only nonnegative, finite, non-subnormal inputs occur in the grid below.
// The small bootstrap backend does not implement sqrt or exp.
fn root(x: f64) -> f64 {
    if x == 0.0 {
        return 0.0;
    }
    let mut y = f64::from_bits((x.to_bits() >> 1) + 0x1ff8000000000000);
    for _i in 0..6 {
        y = 0.5 * (y + x / y);
    }
    y
}
fn decay(x: f64) -> f64 {
    if x > 80.0 {
        return 0.0;
    }
    let mut z = x;
    let mut power = 0;
    while z > 0.15 {
        z *= 0.5;
        power += 1;
    }
    let mut sum = 1.0;
    let mut k = 12.0;
    for _i in 0..12 {
        sum = 1.0 - z * sum / k;
        k -= 1.0;
    }
    for _i in 0..power {
        sum *= sum;
    }
    sum
}
// Boys F0(t) = integral_0^1 exp(-t y²) dy. Positive series avoids cancellation.
fn boys(t: f64) -> f64 {
    if t >= 36.0 {
        return 0.5 * root(PI / t);
    }
    let mut term = 1.0;
    let mut sum = 1.0;
    let mut denominator = 3.0;
    for _i in 0..140 {
        term *= 2.0 * t / denominator;
        sum += term;
        if term < 1.0e-17 * sum {
            break;
        }
        denominator += 2.0;
    }
    decay(t) * sum
}
fn sq(x: f64) -> f64 {
    x * x
}
fn norm_coefficients() -> [f64; 3] {
    let mut c = [0.0; 3];
    for i in 0..3 {
        let z = 2.0 * A[i] / PI;
        c[i] = D[i] * root(z * root(z));
    }
    let mut norm = 0.0;
    for i in 0..3 {
        for j in 0..3 {
            let z = PI / (A[i] + A[j]);
            norm += c[i] * c[j] * z * root(z);
        }
    }
    for i in 0..3 {
        c[i] /= root(norm);
    }
    c
}
#[derive(Clone, Copy)]
struct Pair {
    p: f64,
    x: f64,
    w: f64,
}
struct Product {
    g: [Pair; 9],
    overlap: f64,
    h: f64,
    isolated: f64,
}
// Product of two contracted 1s functions on the same or different centers.
// x is measured along the internuclear axis with nucleus A at x=0.
fn product(r: f64, separation: f64, coeff: &[f64; 3]) -> Product {
    let mut out = Product {
        g: [Pair {
            p: 0.0,
            x: 0.0,
            w: 0.0,
        }; 9],
        overlap: 0.0,
        h: 0.0,
        isolated: 0.0,
    };
    for i in 0..3 {
        for j in 0..3 {
            let p = A[i] + A[j];
            let u = A[i] * A[j] / p;
            let q = u * sq(separation);
            let w = coeff[i] * coeff[j] * decay(q);
            let x = separation * A[j] / p;
            let b = PI / p;
            let ov = w * b * root(b);
            let kinetic = u * (3.0 - 2.0 * q) * ov;
            let va = -2.0 * b * w * boys(p * sq(x));
            let vb = -2.0 * b * w * boys(p * sq(x - r));
            out.g[3 * i + j] = Pair { p, x, w };
            out.overlap += ov;
            out.h += kinetic + va + vb;
            out.isolated += kinetic + va;
        }
    }
    out
}
fn repulsion(a: &Product, b: &Product, offset: f64) -> f64 {
    let mut energy = 0.0;
    let factor = 2.0 * PI * PI * root(PI);
    for i in 0..9 {
        for j in 0..9 {
            let x = a.g[i];
            let y = b.g[j];
            let p = x.p + y.p;
            let pq = x.p * y.p;
            energy += x.w * y.w * factor * boys(pq * sq(x.x - y.x - offset) / p) / (pq * root(p));
        }
    }
    energy
}
// Radial distributions r^2 |R_nl|^2 of exact nonrelativistic H (fixed proton).
pub fn radial(r: f64) -> [f64; 4] {
    let r2 = sq(r);
    let e = decay(r);
    [
        4.0 * r2 * e * e,
        r2 * sq(2.0 - r) * e / 8.0,
        r2 * r2 * e / 24.0,
        16.0 * r2 * r2 * r2 * decay(2.0 * r / 3.0) / (81.0 * 81.0 * 30.0),
    ]
}
// In the even singlet sector only |g²> and |u²> mix. The triplet occupies
// g and u once each. Include the proton-proton term exactly once.
pub fn solve(distance: f64) -> [f64; 16] {
    let r = distance / BOHR;
    let c = norm_coefficients();
    let aa = product(r, 0.0, &c);
    let ab = product(r, r, &c);
    let s = ab.overlap;
    let j = repulsion(&aa, &aa, 0.0);
    let k = repulsion(&aa, &aa, r);
    let l = repulsion(&aa, &ab, 0.0);
    let m = repulsion(&ab, &ab, 0.0);
    let hg = (aa.h + ab.h) / (1.0 + s);
    let hu = (aa.h - ab.h) / (1.0 - s);
    let gg = 2.0 * hg + (j + k + 4.0 * l + 2.0 * m) / (2.0 * sq(1.0 + s)) + 1.0 / r;
    let uu = 2.0 * hu + (j + k - 4.0 * l + 2.0 * m) / (2.0 * sq(1.0 - s)) + 1.0 / r;
    let off = (j - k) / (2.0 * (1.0 - s * s));
    let split = root(sq(gg - uu) + 4.0 * sq(off));
    let ground = 0.5 * (gg + uu - split);
    let triplet = hg + hu + (k - m) / (1.0 - s * s) + 1.0 / r;
    let weight = 0.5 * (1.0 - (uu - gg) / split);
    let isolated = 2.0 * aa.isolated;
    [
        distance,
        ground,
        triplet,
        isolated,
        (ground - isolated) * EV,
        (triplet - isolated) * EV,
        s,
        weight,
        c[0],
        c[1],
        c[2],
        gg,
        uu,
        off,
        -0.5 * EV,
        BOHR,
    ]
}
