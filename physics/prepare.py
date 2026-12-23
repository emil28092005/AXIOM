"""Generate a core-only Rattle build from the same dynamics and packet layout."""
from pathlib import Path
from sys import argv

here = Path(__file__).resolve().parent
out = Path(argv[1])
out.mkdir(parents=True, exist_ok=True)
k = (here/'kernel.rs').read_text()
k = k.replace('self.dot(self).sqrt()', 'root(self.dot(self))')
k = k.replace('(1.0 + DT / 50.0 * (m.target / temp - 1.0)).sqrt()', 'root(1.0 + DT / 50.0 * (m.target / temp - 1.0))')
k = k.replace('(s.n * 9) as f64','real(s.n * 9)')
k += '''
// The reference bootstrap backend lacks sqrt and integer/float conversions.
// Inputs to root are nonnegative, normal finite numbers or zero.
pub fn root(x:f64) -> f64 {
    if x == 0.0 {return 0.0;}
    let mut y = f64::from_bits((x.to_bits() >> 1) + 0x1ff8000000000000);
    for _i in 0..6 {y = 0.5 * (y + x/y);}
    y
}
pub fn real(n:usize) -> f64 {
    let mut x=0.0;
    for _i in 0..n {x += 1.0;}
    x
}
'''
m = (here/'main.rs').read_text()
m = (here/'minimal.rt').read_text() + '\nconst SIZE:' + m.split('const SIZE:',1)[1]
m = m.replace('fn main() {', '#[unconfined]\nfn main() -> u8 {')
m = m[:m.index('    let mut input')] + m[m.index('    loop {'):]
m = m.replace('input.read_exact(&mut buf).is_err()', '!receive(&mut buf)')
m = m.replace('output.write_all(&buf).is_err() || output.flush().is_err()', '!send(&buf)')
m = m.replace('return;', 'return 0;')
for i in range(2):
    m = m.replace(f'get(&buf, {i}) as usize', f'count(get(&buf, {i}))')
m = m.replace('g.counts[i] as f64','real(g.counts[i])')
m = m.replace('(err / (3 * s.n) as f64).sqrt()', 'root(err / real(3 * s.n))')
assert '.sqrt(' not in m+k and ' as f64' not in m+k
(out/'main.rt').write_text(m)
(out/'kernel.rt').write_text(k)
