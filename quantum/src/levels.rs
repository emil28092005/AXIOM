// Nuclear vibration at J=0 on a Born-Oppenheimer potential (eV, Å, fs).
// Boundary conditions: reduced radial wave function u(r_min)=u(r_max)=0.
pub const N: usize = 501;
pub const V: usize = 6;
const DX: f64 = 0.01;
const HBAR: f64 = 0.6582119569509067;
const MASS: [f64; 3] = [52.19842464489176, 69.58638307865205, 104.34504241945712];

fn root(x: f64) -> f64 {
    let mut y = f64::from_bits((x.to_bits() >> 1) + 0x1ff8000000000000);
    for _i in 0..6 {
        y = 0.5 * (y + x / y);
    }
    y
}
fn guard(q: f64) -> f64 {
    if q < 1.0e-18 && q > -1.0e-18 {
        -1.0e-18
    } else {
        q
    }
}
// Numerov discretization. Set s_i=2 mu dx² (U_i-E)/hbar²,
// z_i=(1-s_i/12)u_i and solve a symmetric tridiagonal recurrence
// -z_(i-1)+(2+s_i/(1-s_i/12))z_i-z_(i+1)=0.
// In the range used here the denominators are positive.
// Count negative LDL pivots to locate a level by its node count.
fn count(potential: &[f64; N], k: f64, energy: f64) -> usize {
    let mut n = 0;
    let mut inverse = 0.0;
    for i in 1..N - 1 {
        let s = k * (potential[i] - energy);
        let diag = 2.0 + s / (1.0 - s / 12.0);
        let pivot = guard(diag - inverse);
        if pivot < 0.0 {
            n += 1;
        }
        inverse = 1.0 / pivot;
    }
    n
}

pub fn solve(potential: &[f64; N], isotope: usize, level: usize, u: &mut [f64; N]) -> f64 {
    let k = 2.0 * MASS[isotope] * DX * DX / (HBAR * HBAR);
    let mut lo = -7.0;
    let mut hi = 0.0;
    for _iter in 0..47 {
        let mid = 0.5 * (lo + hi);
        if count(potential, k, mid) <= level {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    let energy = 0.5 * (lo + hi);
    // Inverse iteration with a small negative energy shift. Thomas algorithm.
    let mut inv = [0.0; N];
    let mut factor = [0.0; N];
    for i in 1..N - 1 {
        let s = k * (potential[i] - (energy - 1.0e-7));
        let d = 1.0 - s / 12.0;
        factor[i] = 1.0 / d;
        inv[i] = 1.0 / guard(2.0 + s / d - inv[i - 1]);
        u[i] = 0.0;
    }
    u[0] = 0.0;
    u[N - 1] = 0.0;
    let mut bottom = 1;
    for i in 2..N - 1 {
        if potential[i] < potential[bottom] {
            bottom = i;
        }
    }
    // Seed near the minimum, slightly off centre to reach odd states too.
    if bottom > 5 {
        bottom -= 5;
    }
    u[bottom] = 1.0;
    for _iter in 0..4 {
        for i in 1..N - 1 {
            u[i] = (u[i] + u[i - 1]) * inv[i];
        }
        for j in 1..N - 1 {
            let i = N - 1 - j;
            u[i] += u[i + 1] * inv[i];
        }
    }
    let mut norm = 0.0;
    for i in 1..N - 1 {
        u[i] *= factor[i];
        norm += u[i] * u[i];
    }
    let mut scale = 1.0 / root(norm * DX);
    // Common phase convention: positive on the inner side of the well.
    if u[1] < 0.0 {
        scale = -scale;
    }
    for i in 1..N - 1 {
        u[i] *= scale;
    }
    energy
}
