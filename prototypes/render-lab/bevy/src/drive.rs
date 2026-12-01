use bevy::prelude::*;
use std::{fs, path::Path};

#[derive(Resource)]
pub struct Drive(Vec<(f32, Transform)>);

impl Drive {
    pub fn load(path: &Path) -> Result<Self, String> {
        let contents = fs::read_to_string(path).map_err(|e| e.to_string())?;
        let mut keys = Vec::new();
        for (line, row) in contents.lines().enumerate() {
            let invalid = || format!("Invalid camera key on line {}", line + 1);
            let values: Vec<f32> = row
                .split_whitespace()
                .map(str::parse)
                .collect::<Result<_, _>>()
                .map_err(|_| invalid())?;
            if values.len() != 13
                || !values.iter().all(|x| x.is_finite())
                || values[0] < 0.0
                || keys.last().is_some_and(|(t, _)| *t >= values[0])
            {
                return Err(invalid());
            }
            // The trace stores the camera-to-world rotation in row order.
            let basis = Mat3::from_cols_array(&values[1..10].try_into().unwrap()).transpose();
            if !(basis.transpose() * basis).abs_diff_eq(Mat3::IDENTITY, 0.003)
                || (basis.determinant() - 1.0).abs() > 0.003
            {
                return Err(invalid());
            }
            let position = Vec3::from_slice(&values[10..]);
            keys.push((
                values[0],
                Transform::from_translation(position)
                    .with_rotation(Quat::from_mat3(&basis).normalize()),
            ));
        }
        if keys.len() < 2 {
            return Err("Camera trace needs two keys".into());
        }
        Ok(Self(keys))
    }

    pub fn duration(&self) -> f32 {
        self.0.last().unwrap().0 - self.0[0].0
    }

    pub fn sample(&self, elapsed: f32) -> Transform {
        let t = elapsed + self.0[0].0;
        let end = self.0.partition_point(|(time, _)| *time < t);
        if end == 0 {
            return self.0[0].1;
        }
        if end == self.0.len() {
            return self.0[end - 1].1;
        }
        let (a, from) = self.0[end - 1];
        let (b, to) = self.0[end];
        let weight = (t - a) / (b - a);
        Transform::from_translation(from.translation.lerp(to.translation, weight))
            .with_rotation(from.rotation.slerp(to.rotation, weight))
    }
}
