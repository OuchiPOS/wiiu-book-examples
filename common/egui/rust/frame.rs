use egui::epaint::Primitive;
use egui::{ClippedPrimitive, ImageData, TextureFilter, TextureId, TextureWrapMode, TexturesDelta};

use crate::abi::{
    CafeEguiDraw, CafeEguiFrameOutput, CafeEguiTextureId, CafeEguiTextureUpdate, CafeEguiVertex,
    FILTER_LINEAR, FILTER_NEAREST, TEXTURE_MANAGED, TEXTURE_USER, WRAP_CLAMP, WRAP_MIRRORED_REPEAT,
    WRAP_REPEAT,
};

struct OwnedTextureUpdate {
    texture: CafeEguiTextureId,
    x: u32,
    y: u32,
    width: u32,
    height: u32,
    pixels: Vec<u8>,
    magnification: u32,
    minification: u32,
    wrap_mode: u32,
    is_whole: u32,
}

impl Drop for OwnedTextureUpdate {
    fn drop(&mut self) {
        for byte in &mut self.pixels {
            unsafe { core::ptr::write_volatile(byte, 0) };
        }
        core::sync::atomic::compiler_fence(core::sync::atomic::Ordering::SeqCst);
        self.pixels.clear();
    }
}

struct OwnedDraw {
    clip_rect: [f32; 4],
    texture: CafeEguiTextureId,
    vertices: Vec<CafeEguiVertex>,
    indices: Vec<u32>,
}

#[derive(Default)]
pub struct CafeFrameBuffers {
    owned_updates: Vec<OwnedTextureUpdate>,
    owned_draws: Vec<OwnedDraw>,
    updates: Vec<CafeEguiTextureUpdate>,
    draws: Vec<CafeEguiDraw>,
    frees: Vec<CafeEguiTextureId>,
    skipped_callbacks: u32,
}

impl CafeFrameBuffers {
    #[allow(dead_code)]
    pub fn rebuild(
        &mut self,
        textures_delta: TexturesDelta,
        primitives: Vec<ClippedPrimitive>,
        output: &mut CafeEguiFrameOutput,
    ) {
        self.rebuild_with_clear_color(0x101827ff, textures_delta, primitives, output);
    }

    pub fn rebuild_with_clear_color(
        &mut self,
        clear_color_rgba: u32,
        mut textures_delta: TexturesDelta,
        primitives: Vec<ClippedPrimitive>,
        output: &mut CafeEguiFrameOutput,
    ) {
        self.owned_updates.clear();
        self.owned_draws.clear();
        self.updates.clear();
        self.draws.clear();
        self.frees.clear();
        self.skipped_callbacks = 0;

        let set = std::mem::take(&mut textures_delta.set);
        let free = std::mem::take(&mut textures_delta.free);
        for (texture_id, delta) in set {
            let size = delta.image.size();
            let pixels = match delta.image {
                ImageData::Color(mut image) => {
                    let pixels = image
                        .pixels
                        .iter()
                        .flat_map(|pixel| pixel.to_array())
                        .collect();
                    if let Some(image) = std::sync::Arc::get_mut(&mut image) {
                        for pixel in &mut image.pixels {
                            unsafe { core::ptr::write_volatile(pixel, egui::Color32::TRANSPARENT) };
                        }
                        core::sync::atomic::compiler_fence(core::sync::atomic::Ordering::SeqCst);
                    }
                    pixels
                }
            };
            let [x, y] = delta.pos.unwrap_or([0, 0]);
            self.owned_updates.push(OwnedTextureUpdate {
                texture: encode_texture_id(texture_id),
                x: x as u32,
                y: y as u32,
                width: size[0] as u32,
                height: size[1] as u32,
                pixels,
                magnification: encode_filter(delta.options.magnification),
                minification: encode_filter(delta.options.minification),
                wrap_mode: encode_wrap(delta.options.wrap_mode),
                is_whole: u32::from(delta.pos.is_none()),
            });
        }

        self.updates.extend(
            self.owned_updates
                .iter()
                .map(|update| CafeEguiTextureUpdate {
                    texture: update.texture,
                    x: update.x,
                    y: update.y,
                    width: update.width,
                    height: update.height,
                    pixels_rgba: update.pixels.as_ptr(),
                    row_bytes: update.width * 4,
                    magnification: update.magnification,
                    minification: update.minification,
                    wrap_mode: update.wrap_mode,
                    is_whole: update.is_whole,
                }),
        );

        for primitive in primitives {
            match primitive.primitive {
                Primitive::Mesh(mesh) => {
                    let vertices = mesh.vertices.iter().map(encode_vertex).collect();
                    self.owned_draws.push(OwnedDraw {
                        clip_rect: [
                            primitive.clip_rect.min.x,
                            primitive.clip_rect.min.y,
                            primitive.clip_rect.max.x,
                            primitive.clip_rect.max.y,
                        ],
                        texture: encode_texture_id(mesh.texture_id),
                        vertices,
                        indices: mesh.indices,
                    });
                }
                Primitive::Callback(_) => {
                    self.skipped_callbacks = self.skipped_callbacks.saturating_add(1);
                }
            }
        }

        self.draws
            .extend(self.owned_draws.iter().map(|draw| CafeEguiDraw {
                clip_rect: draw.clip_rect,
                texture: draw.texture,
                vertices: draw.vertices.as_ptr(),
                vertex_count: draw.vertices.len() as u32,
                indices: draw.indices.as_ptr(),
                index_count: draw.indices.len() as u32,
            }));
        self.frees.extend(free.into_iter().map(encode_texture_id));

        *output = CafeEguiFrameOutput {
            clear_color_rgba,
            texture_updates: self.updates.as_ptr(),
            texture_update_count: self.updates.len() as u32,
            draws: self.draws.as_ptr(),
            draw_count: self.draws.len() as u32,
            texture_frees: self.frees.as_ptr(),
            texture_free_count: self.frees.len() as u32,
            skipped_callback_count: self.skipped_callbacks,
        };
    }
}

fn encode_vertex(vertex: &egui::epaint::Vertex) -> CafeEguiVertex {
    CafeEguiVertex {
        pos: [vertex.pos.x, vertex.pos.y],
        // egui may extrapolate UVs by half a pixel for the transparent
        // anti-aliasing fringe of textured shapes. SDL_RenderGeometryRaw
        // rejects any textured UV outside 0..=1 before it reaches the Wii U
        // renderer, so match this backend's clamp-to-edge behavior here.
        uv: [vertex.uv.x.clamp(0.0, 1.0), vertex.uv.y.clamp(0.0, 1.0)],
        color: vertex.color.to_array(),
    }
}

pub fn encode_texture_id(texture_id: TextureId) -> CafeEguiTextureId {
    match texture_id {
        TextureId::Managed(value) => CafeEguiTextureId {
            kind: TEXTURE_MANAGED,
            reserved: 0,
            value,
        },
        TextureId::User(value) => CafeEguiTextureId {
            kind: TEXTURE_USER,
            reserved: 0,
            value,
        },
    }
}

fn encode_filter(filter: TextureFilter) -> u32 {
    match filter {
        TextureFilter::Nearest => FILTER_NEAREST,
        TextureFilter::Linear => FILTER_LINEAR,
    }
}

fn encode_wrap(wrap: TextureWrapMode) -> u32 {
    match wrap {
        TextureWrapMode::ClampToEdge => WRAP_CLAMP,
        TextureWrapMode::Repeat => WRAP_REPEAT,
        TextureWrapMode::MirroredRepeat => WRAP_MIRRORED_REPEAT,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn texture_id_kind_is_preserved() {
        assert_eq!(
            encode_texture_id(TextureId::Managed(9)).kind,
            TEXTURE_MANAGED
        );
        assert_eq!(encode_texture_id(TextureId::User(9)).kind, TEXTURE_USER);
        assert_eq!(encode_texture_id(TextureId::User(9)).value, 9);
    }

    #[test]
    fn vertex_uv_is_clamped_for_sdl_geometry() {
        let vertex = egui::epaint::Vertex {
            pos: egui::pos2(12.0, 24.0),
            uv: egui::pos2(-0.014_706, 1.01),
            color: egui::Color32::WHITE,
        };

        assert_eq!(encode_vertex(&vertex).uv, [0.0, 1.0]);
    }
}
