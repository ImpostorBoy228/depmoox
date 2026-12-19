use anyhow::{Context, Result};
use neural::{infer, load_model, read_wav};
use std::path::PathBuf;

fn main() -> Result<()> {
    let mut args = std::env::args().skip(1);
    let wav_path = PathBuf::from(
        args.next()
            .context("usage: neural <audio.wav> [model.onnx]")?,
    );
    let model_path =
        PathBuf::from(args.next().unwrap_or_else(|| {
            "/home/impostorboy/temp/MERT-v1-95M-onnx/mert-v1-95m.onnx".to_string()
        }));

    let samples = read_wav(&wav_path)?;
    let n = samples.len();

    let mut session = load_model(&model_path)?;
    let emb = infer(&mut session, &samples)?;

    println!("samples: {n}");
    println!("emb dim: {}", emb.len());
    println!("emb[0..8]: {:.6?}", &emb[..8.min(emb.len())]);
    Ok(())
}
