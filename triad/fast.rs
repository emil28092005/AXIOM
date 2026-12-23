// The simulation is shared verbatim with Rattle's native command line.
#[path = "native/surface.rt"]
mod surface;

use surface::{COUNT, LEN};

#[no_mangle]
pub unsafe extern "C" fn axtr_valid(grid: *const [f64; COUNT]) -> i32 {
    if grid.is_null() {
        return 0;
    }
    let g = &*grid;
    (g[0] == 0.25
        && g[surface::N - 1] >= 6.5
        && g.iter().all(|v| v.abs() <= 1.0e5)
        && g[..surface::N].windows(2).all(|pair| pair[0] < pair[1])) as i32
}

#[no_mangle]
pub unsafe extern "C" fn axtr_run(
    grid: *const [f64; COUNT],
    state: *mut [f64; LEN],
    count: usize,
    results: *mut [f64; LEN],
) -> i32 {
    if grid.is_null() || state.is_null() || count == 0 || count > 100_000 {
        return 1;
    }
    let mut s = *state;
    s[19] = count as f64;
    for i in 0..count {
        if !surface::advance(&mut s, &*grid) {
            return 2;
        }
        if !results.is_null() {
            *results.add(i) = s;
        }
    }
    *state = s;
    0
}
