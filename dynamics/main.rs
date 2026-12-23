// Fast development build uses the exact same numerical source as Rattle.
#[path = "native/verlet.rt"]
mod verlet;
use std::io::{self, Read, Write};
fn main() -> io::Result<()> {
    let mut input = io::stdin().lock();
    let mut output = io::stdout().lock();
    let mut packet = [0_u8; verlet::SIZE * 8];
    let mut state = [0_f64; verlet::SIZE];
    while input.read_exact(&mut packet).is_ok() {
        for (chunk, value) in packet.chunks_exact(8).zip(&mut state) {
            *value = f64::from_le_bytes(chunk.try_into().unwrap());
        }
        verlet::integrate(&mut state);
        for (chunk, value) in packet.chunks_exact_mut(8).zip(state) {
            chunk.copy_from_slice(&value.to_le_bytes());
        }
        output.write_all(&packet)?;
        output.flush()?;
    }
    Ok(())
}
