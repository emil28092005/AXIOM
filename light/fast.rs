#[path = "native/vertex.rt"]
mod vertex;

#[no_mangle]
pub unsafe extern "C" fn axli_run(row: *mut [f64; vertex::LEN]) -> i32 {
    if row.is_null() {
        return 1;
    }
    let mut s=[0.;vertex::LEN];
    std::ptr::copy_nonoverlapping(row.cast::<f64>(), s.as_mut_ptr(), 12);
    if !vertex::run(&mut s) {
        return 2;
    }
    *row = s;
    0
}
