use anyhow::{Context, Result};
use ndarray::Array2;
use ort::environment::Environment;
use ort::session::Session;
use ort::value::Value;
use std::collections::HashMap;
use std::ffi::{CStr, c_char};
use std::path::Path;
use std::sync::{Mutex, OnceLock};

pub fn read_wav(path: &Path) -> Result<Vec<f32>> {
    let mut r =
        hound::WavReader::open(path).with_context(|| format!("open wav: {}", path.display()))?;
    let spec = r.spec();
    let max = (1i64 << (spec.bits_per_sample - 1)) as f32;
    let samples = r
        .samples::<i32>()
        .map(|s| s.map(|v| v as f32 / max))
        .collect::<std::result::Result<Vec<f32>, _>>()?;
    Ok(samples)
}

pub fn pcm_i16_to_f32(samples: &[i16]) -> Vec<f32> {
    samples.iter().map(|&v| v as f32 / 32768.0).collect()
}

pub fn normalize(x: &mut [f32]) {
    let n = x.len() as f32;
    let mean = x.iter().sum::<f32>() / n;
    let var = x.iter().map(|v| (v - mean).powi(2)).sum::<f32>() / n;
    let std = (var + 1e-7).sqrt();
    for v in x.iter_mut() {
        *v = (*v - mean) / std;
    }
}

fn get_env() -> Result<&'static Environment> {
    static ENV: OnceLock<Environment> = OnceLock::new();
    if let Some(env) = ENV.get() {
        return Ok(env);
    }
    let env = ort::init().build()?;
    Ok(ENV.get_or_init(|| env))
}

pub fn load_model(path: &Path) -> Result<Session> {
    let env = get_env()?;
    let session = Session::builder(env)?
        .with_optimization_level(ort::session::builder::GraphOptimizationLevel::Level3)
        .map_err(|e| anyhow::anyhow!("{e}"))?
        .commit_from_file(path)
        .map_err(|e| anyhow::anyhow!("load model {}: {e}", path.display()))?;
    Ok(session)
}

fn with_session<T>(path: &Path, f: impl FnOnce(&mut Session) -> Result<T>) -> Result<T> {
    static SESSIONS: OnceLock<Mutex<HashMap<String, Session>>> = OnceLock::new();
    let sessions = SESSIONS.get_or_init(|| Mutex::new(HashMap::new()));
    let key = path.to_string_lossy().into_owned();
    let mut sessions = sessions
        .lock()
        .map_err(|_| anyhow::anyhow!("session cache poisoned"))?;
    if !sessions.contains_key(&key) {
        let session = load_model(path)?;
        sessions.insert(key.clone(), session);
    }
    let session = sessions.get_mut(&key).expect("session was inserted");
    f(session)
}

fn infer_chunk(session: &mut Session, samples: &[f32]) -> Result<Vec<f32>> {
    let n = samples.len();
    let input = Value::from_array(Array2::<f32>::from_shape_vec((1, n), samples.to_vec())?)?;
    let mask = Value::from_array(Array2::<i64>::ones((1, n)))?;

    let out = session.run(ort::inputs![
        "input_values" => input,
        "attention_mask" => mask
    ])?;

    let (shape, data) = out["last_hidden_state"].try_extract_tensor::<f32>()?;
    let (steps, dim) = (shape[1] as usize, shape[2] as usize);

    let mut emb = vec![0f32; dim];
    for t in 0..steps {
        for d in 0..dim {
            emb[d] += data[t * dim + d];
        }
    }
    for v in &mut emb {
        *v /= steps as f32;
    }
    Ok(emb)
}

const CHUNK_SAMPLES: usize = 24000 * 5;

pub fn infer(session: &mut Session, samples: &[f32]) -> Result<Vec<f32>> {
    let mut emb_sum: Vec<f32> = Vec::new();
    let mut chunks = 0usize;
    let mut start = 0usize;
    while start < samples.len() {
        let end = (start + CHUNK_SAMPLES).min(samples.len());
        let mut chunk = samples[start..end].to_vec();
        if chunk.len() < 400 && start > 0 {
            break;
        }
        normalize(&mut chunk);
        let emb = infer_chunk(session, &chunk)?;
        if emb_sum.is_empty() {
            emb_sum = emb;
        } else {
            for (a, b) in emb_sum.iter_mut().zip(emb) {
                *a += b;
            }
        }
        chunks += 1;
        start = end;
    }
    if chunks > 1 {
        for v in &mut emb_sum {
            *v /= chunks as f32;
        }
    }
    Ok(emb_sum)
}

/// C API: инференс MERT.
/// `model_path` - null-terminated путь к .onnx
/// `samples`    - указатель на PCM int16 (mono, 24kHz), длина `n_samples`
/// `out_len`    - сюда записывается длина эмбеддинга
/// Возвращает C-массив f32 (эмбеддинг) или null при ошибке.
/// Освободить через `mert_free_embedding`.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn mert_infer(
    model_path: *const c_char,
    samples: *const i16,
    n_samples: usize,
    out_len: *mut usize,
) -> *mut f32 {
    let res = (|| -> Result<Vec<f32>> {
        anyhow::ensure!(!model_path.is_null() && !samples.is_null() && n_samples > 0);
        let path = unsafe { CStr::from_ptr(model_path) }.to_str()?;
        let pcm_i16 = unsafe { std::slice::from_raw_parts(samples, n_samples) };
        let pcm = pcm_i16_to_f32(pcm_i16);
        with_session(Path::new(path), |session| infer(session, &pcm))
    })();

    match res {
        Ok(mut emb) => {
            if !out_len.is_null() {
                unsafe {
                    *out_len = emb.len();
                }
            }
            let ptr = emb.as_mut_ptr();
            std::mem::forget(emb);
            ptr
        }
        Err(e) => {
            eprintln!("mert_infer error: {e:#}");
            std::ptr::null_mut()
        }
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn mert_free(ptr: *mut f32, len: usize) {
    if !ptr.is_null() && len > 0 {
        unsafe {
            drop(Vec::from_raw_parts(ptr, len, len));
        }
    }
}
