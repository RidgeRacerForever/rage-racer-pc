mod drive;
use bevy::{
    app::{AppExit, ScheduleRunnerPlugin},
    asset::RenderAssetUsages,
    camera::RenderTarget,
    light::Skybox,
    prelude::*,
    render::{
        render_resource::{
            Extent3d, TextureDimension, TextureFormat, TextureViewDescriptor, TextureViewDimension,
        },
        view::screenshot::{Screenshot, ScreenshotCaptured},
    },
    window::ExitCondition,
};
use drive::Drive;
use std::time::{Duration, Instant};

#[derive(Resource)]
struct Probe {
    image: Handle<Image>,
    start: Instant,
    ready_frames: u32,
    captured: bool,
}

// The comparison uses the same Mythical Coast sky endpoints as the Godot capture.
// A cubemap keeps the horizon in world space as the race camera pitches and banks.
fn coast_sky() -> Image {
    let size = 64;
    let horizon = Vec3::new(0.658824, 0.470588, 0.282353);
    let zenith = Vec3::new(0.054902, 0.054902, 0.117647);
    let bottom = Vec3::new(0.0, 0.0, 0.047059);
    let mut rgba = Vec::new();
    for face in 0..6 {
        for y in 0..size {
            for x in 0..size {
                let u = (x as f32 + 0.5) * 2.0 / size as f32 - 1.0;
                let v = (y as f32 + 0.5) * 2.0 / size as f32 - 1.0;
                let vertical = match face {
                    2 => 1.0,
                    3 => -1.0,
                    _ => -v,
                } / (1.0 + u * u + v * v).sqrt();
                let rgb = horizon.lerp(
                    if vertical > 0.0 { zenith } else { bottom },
                    vertical.abs().sqrt(),
                );
                rgba.extend(
                    rgb.to_array()
                        .map(|channel| (channel * 255.0).round() as u8),
                );
                rgba.push(255);
            }
        }
    }
    let mut image = Image::new(
        Extent3d {
            width: size,
            height: size,
            depth_or_array_layers: 6,
        },
        TextureDimension::D2,
        rgba,
        TextureFormat::Rgba8UnormSrgb,
        RenderAssetUsages::RENDER_WORLD,
    );
    image.texture_view_descriptor = Some(TextureViewDescriptor {
        dimension: Some(TextureViewDimension::Cube),
        ..default()
    });
    image
}

fn setup(mut commands: Commands, assets: Res<AssetServer>, mut images: ResMut<Assets<Image>>) {
    let image = images.add(Image::new_target_texture(
        1280,
        720,
        TextureFormat::Bgra8UnormSrgb,
        None,
    ));
    commands.spawn(WorldAssetRoot(
        assets.load(GltfAssetLabel::Scene(0).from_asset("coast.glb")),
    ));
    commands.spawn((
        DirectionalLight {
            color: Color::srgb(0.748, 0.534, 0.321),
            shadow_maps_enabled: true,
            ..default()
        },
        Transform::from_rotation(Quat::from_euler(EulerRot::YXZ, -0.68155, -0.73308, 0.0)),
    ));
    let pose = Mat3::from_cols(
        Vec3::new(0.025929, 0.094971, 0.995142),
        Vec3::new(-0.001527, 0.995480, -0.094963),
        Vec3::new(-0.999663, 0.000943, 0.025957),
    );
    commands.spawn((
        Camera3d::default(),
        Skybox {
            image: Some(images.add(coast_sky())),
            brightness: 1000.0,
            ..default()
        },
        DistanceFog {
            color: Color::srgb(0.188235, 0.188235, 0.156863),
            falloff: FogFalloff::Linear {
                start: 46.875,
                end: 234.375,
            },
            ..default()
        },
        RenderTarget::Image(image.clone().into()),
        Projection::Perspective(PerspectiveProjection {
            fov: 41.112_f32.to_radians(),
            near: 0.03125,
            far: 512.0,
            ..default()
        }),
        Transform::from_xyz(1370.53125, -185.33786, -390.59375)
            .with_rotation(Quat::from_mat3(&pose)),
    ));
    commands.insert_resource(Probe {
        image,
        start: Instant::now(),
        ready_frames: 0,
        captured: false,
    });
}

fn capture(
    mut commands: Commands,
    mut probe: ResMut<Probe>,
    meshes: Query<&Mesh3d>,
    drive: Option<Res<Drive>>,
    mut camera: Single<&mut Transform, With<Camera3d>>,
    mut exit: MessageWriter<AppExit>,
) {
    if probe.start.elapsed() > Duration::from_secs(120) {
        eprintln!("Coast import or capture timed out");
        exit.write(AppExit::error());
        return;
    }
    if meshes.is_empty() {
        return;
    }
    probe.ready_frames += 1;
    if probe.ready_frames < 120 || probe.captured {
        return;
    }
    if let Some(drive) = drive {
        let elapsed = (probe.ready_frames - 120) as f32 / 60.0;
        **camera = drive.sample(elapsed);
        if elapsed < drive.duration() {
            return;
        }
        eprintln!(
            "Replayed {} frames, {:.3} seconds of recorded camera motion",
            probe.ready_frames - 119,
            drive.duration()
        );
    }
    probe.captured = true;
    {
        eprintln!("Ready: {} mesh entities", meshes.iter().count());
        commands
            .spawn(Screenshot::image(probe.image.clone()))
            .observe(
                |shot: On<ScreenshotCaptured>, mut exit: MessageWriter<AppExit>| {
                    let path = std::env::var("COAST_CAPTURE").expect("COAST_CAPTURE");
                    shot.image
                        .clone()
                        .try_into_dynamic()
                        .unwrap()
                        .to_rgb8()
                        .save(path)
                        .unwrap();
                    exit.write(AppExit::Success);
                },
            );
    }
}
fn main() {
    let mut app = App::new();
    if let Some(path) = std::env::var_os("COAST_CAMERA_TRACE") {
        app.insert_resource(
            Drive::load(std::path::Path::new(&path)).expect("invalid COAST_CAMERA_TRACE"),
        );
    }
    app.insert_resource(ClearColor(Color::srgb(0.6588, 0.4706, 0.2824)))
        .add_plugins(
            DefaultPlugins
                .set(AssetPlugin {
                    file_path: std::env::var("COAST_ASSETS").expect("COAST_ASSETS"),
                    ..default()
                })
                .set(WindowPlugin {
                    primary_window: None,
                    exit_condition: ExitCondition::DontExit,
                    ..default()
                }),
        )
        .add_plugins(ScheduleRunnerPlugin::run_loop(Duration::from_millis(12)))
        .add_systems(Startup, setup)
        .add_systems(Update, capture)
        .run();
}
