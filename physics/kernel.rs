// Å, fs, unified atomic mass units, kJ/mol. One triplet per water, O H H.
pub const MAX: usize = 192;
pub const DT: f64 = 0.25;
const KQ: f64 = 1389.35457644382;
const Q: f64 = 0.41;
const MASS: [f64; 3] = [15.9994, 1.008, 1.008];
const GAS: f64 = 0.008314462618;
const ZERO: V = V {
    x: 0.0,
    y: 0.0,
    z: 0.0,
};
#[derive(Clone, Copy)]
pub struct V {
    pub x: f64,
    pub y: f64,
    pub z: f64,
}
impl V {
    fn add(self, v: V) -> V {
        V {
            x: self.x + v.x,
            y: self.y + v.y,
            z: self.z + v.z,
        }
    }
    fn sub(self, v: V) -> V {
        self.add(v.mul(-1.0))
    }
    fn mul(self, k: f64) -> V {
        V {
            x: self.x * k,
            y: self.y * k,
            z: self.z * k,
        }
    }
    fn dot(self, v: V) -> f64 {
        self.x * v.x + self.y * v.y + self.z * v.z
    }
    fn len(self) -> f64 {
        self.dot(self).sqrt()
    }
}
pub struct State {
    pub n: usize,
    pub x: [V; MAX],
    pub v: [V; MAX],
}
pub struct Model {
    pub radius: f64,
    pub wall: f64,
    pub target: f64,
}
pub struct Field {
    pub f: [V; MAX],
    pub energy: f64,
    pub counts: [usize; 3],
}
fn apply(a: &mut [V; MAX], i: usize, f: V) {
    a[i] = a[i].add(f)
}
fn pair(a: &mut [V; MAX], i: usize, j: usize, f: V) {
    apply(a, i, f);
    apply(a, j, f.mul(-1.0));
}
// A quintic switch with two vanishing derivatives at each endpoint.
// radius=0 denotes a fully site-resolved reference.
pub fn blend(r: f64, radius: f64) -> (f64, f64) {
    if radius == 0.0 || r <= radius {
        return (1.0, 0.0);
    }
    if r >= radius + 1.5 {
        return (0.0, 0.0);
    }
    // Evaluate the small weight first to avoid cancellation near either boundary.
    let inner = r < radius + 0.75;
    let t = if inner {
        (r - radius) / 1.5
    } else {
        (radius + 1.5 - r) / 1.5
    };
    let small = t * t * t * (10.0 + t * (-15.0 + 6.0 * t));
    (
        if inner { 1.0 - small } else { small },
        -20.0 * t * t * (1.0 - t) * (1.0 - t),
    )
}
pub fn evaluate(s: &State, m: &Model) -> Field {
    let mut g = Field {
        f: [ZERO; MAX],
        energy: 0.0,
        counts: [0; 3],
    };
    let mut mu = [ZERO; MAX];
    for a in 0..s.n {
        let i = 3 * a;
        let o = s.x[i];
        let u = s.x[i + 1].sub(o);
        let v = s.x[i + 2].sub(o);
        mu[a] = u.add(v).mul(Q);
        let ru = u.len();
        let rv = v.len();
        let du = u.mul(1.0 / ru);
        let dv = v.mul(1.0 / rv);
        let c = du.dot(dv);
        let dl = ru - 1.012;
        let dr = rv - 1.012;
        // Cosine bend with the same local stiffness as a harmonic angle.
        let c0 = -0.39458349105523366;
        let dc = c - c0;
        let kb = 1059.162 * 4.184;
        let ka = 75.9 * 4.184 / (1.0 - c0 * c0);
        g.energy += 0.5 * (kb * (dl * dl + dr * dr) + ka * dc * dc);
        pair(
            &mut g.f,
            i + 1,
            i,
            du.mul(-kb * dl).add(dv.sub(du.mul(c)).mul(-ka * dc / ru)),
        );
        pair(
            &mut g.f,
            i + 2,
            i,
            dv.mul(-kb * dr).add(du.sub(dv.mul(c)).mul(-ka * dc / rv)),
        );
        let dist = o.len();
        if dist > m.wall {
            let over = dist - m.wall;
            g.energy += 50.0 * over * over;
            apply(&mut g.f, i, o.mul(-100.0 * over / dist));
        }
    }
    let charges = [-2.0 * Q, Q, Q];
    for a in 0..s.n {
        let i = 3 * a;
        for b in 0..a {
            let j = 3 * b;
            let d = s.x[i].sub(s.x[j]);
            let r = d.len();
            let inv = 1.0 / r;
            let n = d.mul(inv);
            let sig = 3.16549 * inv;
            let ss = sig * sig;
            let h = ss * ss * ss;
            let lj = 4.0 * 0.650194;
            g.energy += lj * h * (h - 1.0);
            let mut radial = lj * 6.0 * h * (2.0 * h - 1.0) * inv;
            let (w, dw) = blend(r, m.radius);
            let near = m.radius == 0.0 || r <= m.radius;
            let distant = !near && r >= m.radius + 1.5;
            g.counts[if near {
                0
            } else if distant {
                2
            } else {
                1
            }] += 1;
            let mut full = 0.0;
            let mut far = 0.0;
            if !distant {
                for k in 0..3 {
                    for l in 0..3 {
                        let t = s.x[i + k].sub(s.x[j + l]);
                        let it = 1.0 / t.len();
                        let e = KQ * charges[k] * charges[l] * it;
                        full += e;
                        pair(&mut g.f, i + k, j + l, t.mul(w * e * it * it));
                    }
                }
            }
            if !near {
                let p = mu[a];
                let q = mu[b];
                let pn = p.dot(n);
                let qn = q.dot(n);
                let pq = p.dot(q);
                let factor = KQ * inv * inv * inv;
                far = factor * (pq - 3.0 * pn * qn);
                // Both the origin and the dipole moment depend on atomic positions.
                let f = p.mul(qn).add(q.mul(pn)).add(n.mul(pq - 5.0 * pn * qn));
                pair(&mut g.f, i, j, f.mul(3.0 * (1.0 - w) * factor * inv));
                let fa = n.mul(3.0 * qn).sub(q).mul(Q * (1.0 - w) * factor);
                let fb = n.mul(3.0 * pn).sub(p).mul(Q * (1.0 - w) * factor);
                for k in 1..3 {
                    pair(&mut g.f, i + k, i, fa);
                    pair(&mut g.f, j + k, j, fb);
                }
            }
            g.energy += w * full + (1.0 - w) * far;
            radial -= dw * (full - far);
            pair(&mut g.f, i, j, n.mul(radial));
        }
    }
    g
}
pub fn kinetic(s: &State) -> f64 {
    let mut ke = 0.0;
    for i in 0..3 * s.n {
        ke += 5000.0 * MASS[i % 3] * s.v[i].dot(s.v[i]);
    }
    ke
}
pub fn temperature(s: &State) -> f64 {
    2.0 * kinetic(s) / (GAS * (s.n * 9) as f64)
}
pub fn advance(s: &mut State, m: &Model, steps: usize) -> Field {
    let mut g = evaluate(s, m);
    for _step in 0..steps {
        for i in 0..3 * s.n {
            s.v[i] = s.v[i].add(g.f[i].mul(0.00005 * DT / MASS[i % 3]));
            s.x[i] = s.x[i].add(s.v[i].mul(DT));
        }
        g = evaluate(s, m);
        for i in 0..3 * s.n {
            s.v[i] = s.v[i].add(g.f[i].mul(0.00005 * DT / MASS[i % 3]));
        }
        if m.target > 0.0 {
            let temp = temperature(s);
            if temp > 0.000001 {
                let scale = (1.0 + DT / 50.0 * (m.target / temp - 1.0)).sqrt();
                for i in 0..3 * s.n {
                    s.v[i] = s.v[i].mul(scale);
                }
            }
        }
    }
    g
}
pub fn empty() -> State {
    State {
        n: 0,
        x: [ZERO; MAX],
        v: [ZERO; MAX],
    }
}
