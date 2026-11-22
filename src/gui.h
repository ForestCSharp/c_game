#pragma once

#include "stretchy_buffer.h"
#include "basic_types.h"
#include "math/basic_math.h"
#include "math/float_vec.h"
#include "truetype.h"

/*
    Naming Conventions
    -> User-friendly 'free' control functions
        -> gui_<control>
        -> ex:
 * gui_button, gui_text
    -> window based functions
        -> gui_window_<control>
        -> ex: gui_window_button

 * -> internal functions
        -> gui_make_<control/primitive>
        -> ex: gui_make_button, gui_make_text
    ->
 * low-level drawing functions
        -> gui_draw_<primitive>
        -> doesn't depend on context, only takes in
 * draw_data
*/

// Must match the DRAW_MODE defines in gui.frag
typedef enum GuiDrawMode
{
    GUI_DRAW_MODE_SOLID = 0,
    GUI_DRAW_MODE_GLYPH = 1, // Slug: uv is the position in font units
} GuiDrawMode;

typedef struct GuiVert
{
    GpuVec2 position;
    GpuVec2 uv;
    GpuVec4 color;
    i32 draw_mode;   // GuiDrawMode
    u32 glyph_index; // Codepoint, for GUI_DRAW_MODE_GLYPH
	u32 padding[2];
} GuiVert;

// Per-codepoint glyph record for Slug text rendering. Must match GuiGlyph in the gui shaders (std430).
typedef struct GuiGlyph
{
    GpuVec4 bounds;     // x_min, y_min, x_max, y_max in font units
    u32 band_offset; // Index of the glyph's first band header in TTFFont.band_data
    u32 band_count;  // Bands per direction
    u32 padding[2];
} GuiGlyph;
_Static_assert(sizeof(GuiGlyph) == 32, "GuiGlyph must match its std430 layout in the gui shaders");
_Static_assert(sizeof(TTFCurve) == 24, "TTFCurve must match its std430 layout in the gui shaders");

typedef struct GuiRect
{
    GpuVec2 position;
    GpuVec2 size;
    u32 z_order;
} GuiRect;

typedef struct GuiWindow
{
    char name[256];
    GuiRect window_rect;
    f32 scroll_amount;
    bool is_expanded;
    bool is_open;
    bool is_resizable;
    bool is_movable;

    // Internal Vars
    bool is_moving; // Are we currently dragging this window
    bool is_resizing; // Are we currently resizing this window
    bool is_scrolling; // Are we currently scrolling this window
    u32 num_controls; // Next Index in window's list of controls

    // GuiDrawData draw_data;  //Stores window's local draw data //TODO:
} GuiWindow;

typedef struct GuiFrameState
{
    GpuVec2 screen_size;
    GpuVec2 mouse_pos;
    bool mouse_buttons[3];
    sbuffer(GuiWindow) open_windows; // FCS TODO: Store all active window data (can check if is_moving or is_resizing)
} GuiFrameState;

typedef struct GuiDrawData
{
    sbuffer(GuiVert) vertices;
    sbuffer(u32) indices;
} GuiDrawData;

typedef struct GuiFont {
    TTFFont ttf_font;
} GuiFont;

typedef struct GuiContext
{
    GuiFrameState frame_state;
    GuiFrameState prev_frame_state;
    GuiDrawData draw_data; //FCS TODO: we need one of these per frame-in-flight...

    GuiFont default_font;
} GuiContext;

typedef enum GuiClickState
{
    GUI_RELEASED,
    GUI_HOVERED,
    GUI_HELD,
    GUI_CLICKED,
} GuiClickState;

typedef enum GuiAlignment
{
    GUI_ALIGN_LEFT,
    GUI_ALIGN_CENTER,
} GuiAlignment;

typedef struct GuiButtonStyleArgs
{
    GpuVec4 released_color;
    GpuVec4 hovered_color;
    GpuVec4 held_color;
    GuiAlignment text_alignment;
    f32 text_padding;
} GuiButtonStyleArgs;

static const GuiButtonStyleArgs default_button_style = {
    .released_color = {0.0, 0.0, 0.0, 0.75f},
    .hovered_color = {0.4, 0.0, 0.0, 0.75f},
    .held_color = {1.0, 0.0, 0.0, 1.0},
    .text_alignment = GUI_ALIGN_CENTER,
    .text_padding = 15.0f,
};

GpuVec4 gui_style_get_button_color(const GuiButtonStyleArgs* const in_style_args, const GuiClickState in_click_state)
{
    switch (in_click_state)
    {
    case GUI_RELEASED:
        return in_style_args->released_color;
    case GUI_HOVERED:
        return in_style_args->hovered_color;
    case GUI_HELD:
    case GUI_CLICKED:
        return in_style_args->held_color;
    default:
        return in_style_args->released_color;
    }
}

//FCS TODO: REMOVE
bool gui_load_font(const char* filename, GuiFont* out_font)
{
    assert(out_font != NULL);

    *out_font = (GuiFont) {};

    return ttf_init(&out_font->ttf_font, filename);
}

bool gui_rect_intersects_point(const GuiRect in_rect, const GpuVec2 in_point)
{
    return in_point.x >= in_rect.position.x
		&& in_point.x <= in_rect.position.x + in_rect.size.x
		&& in_point.y >= in_rect.position.y
		&& in_point.y <= in_rect.position.y + in_rect.size.y;
}

GuiRect gui_rect_scale(const GuiRect in_rect, const GpuVec2 in_scale)
{
    return (GuiRect){
        .position =
         {
             .x = in_rect.position.x * in_scale.x,
             .y = in_rect.position.y * in_scale.y,
         },
        .size = {
            .x = in_rect.size.x * in_scale.x,
            .y = in_rect.size.y * in_scale.y,
        }
    };
}

void gui_init(GuiContext* out_context)
{
    GuiFrameState default_frame_state = {
        .screen_size = gpu_vec2_new(1920, 1080),
        .mouse_pos = gpu_vec2_new(0, 0),
        .mouse_buttons = {false, false, false},
        .open_windows = NULL,
    };

    *out_context = (GuiContext){.frame_state = default_frame_state,
        .prev_frame_state = default_frame_state,
        .draw_data = (GuiDrawData){
            .vertices = NULL,
            .indices = NULL,
        }};

    if (!gui_load_font("data/fonts/Menlo-Regular.ttf", &out_context->default_font))
    {
        printf("failed to load default font\n");
        exit(1);
    }
}

void gui_shutdown(GuiContext* in_context)
{
    sb_free(in_context->draw_data.vertices);
    sb_free(in_context->draw_data.indices);
    sb_free(in_context->frame_state.open_windows);
    sb_free(in_context->prev_frame_state.open_windows);

    // Clean up TTF Font
    ttf_free(&in_context->default_font.ttf_font);
}

void gui_begin_frame(GuiContext* const in_context, GuiFrameState frame_state)
{
    // Clean up previous frame state before reassign
    sb_free(in_context->prev_frame_state.open_windows);
    in_context->prev_frame_state = in_context->frame_state;
    in_context->frame_state = frame_state;

    // Clear old vertex + index buffer data
    // TODO: don't realloc these arrays each frame, need sb_reset that clears count but not capacity
    sb_free(in_context->draw_data.vertices);
    sb_free(in_context->draw_data.indices);
}

static GpuVec2 gui_inverse_screen_size(const GuiContext* context)
{
    const GpuVec2 size = context->frame_state.screen_size;
    return gpu_vec2_new(1.0f / size.x, 1.0f / size.y);
}

GuiRect gui_make_fullscreen_rect(const GuiContext* const in_context, const u32 in_z_order)
{
    return (GuiRect){
        .position =
            {
                .x = 0,
                .y = 0,
            },
        .size = in_context->frame_state.screen_size,
        .z_order = in_z_order,
    };
}

/* positions: [0,1] range */
void gui_draw_tri(GuiDrawData* const in_draw_data, GuiVert vertices[3])
{
    u32 next_vert_idx = sb_count(in_draw_data->vertices);

    // Indices
    sb_push(in_draw_data->indices, next_vert_idx + 0);
    sb_push(in_draw_data->indices, next_vert_idx + 1);
    sb_push(in_draw_data->indices, next_vert_idx + 2);

    // Vertices
    sb_push(in_draw_data->vertices, vertices[0]);
    sb_push(in_draw_data->vertices, vertices[1]);
    sb_push(in_draw_data->vertices, vertices[2]);
}

/* positions: [0,1] range */
void gui_draw_quad(GuiDrawData* const in_draw_data, GuiVert vertices[4])
{

    u32 next_vert_idx = sb_count(in_draw_data->vertices);

    // Indices
    sb_push(in_draw_data->indices, next_vert_idx + 0);
    sb_push(in_draw_data->indices, next_vert_idx + 1);
    sb_push(in_draw_data->indices, next_vert_idx + 2);

    sb_push(in_draw_data->indices, next_vert_idx + 1);
    sb_push(in_draw_data->indices, next_vert_idx + 2);
    sb_push(in_draw_data->indices, next_vert_idx + 3);

    // Vertices
    sb_push(in_draw_data->vertices, vertices[0]);
    sb_push(in_draw_data->vertices, vertices[1]);
    sb_push(in_draw_data->vertices, vertices[2]);
    sb_push(in_draw_data->vertices, vertices[3]);
}

/* Currently takes in screen-space coordinates (i.e in pixels) and converts to [0,1] range where (0,0) is top-left and

 * * (1,1) is bottom right */
void gui_draw_box_ex(GuiDrawData* const in_draw_data, const GuiRect* const in_rect, const GpuVec4* const in_color, const GuiRect* const in_uv_rect,
    const GuiDrawMode in_draw_mode, const u32 in_glyph_index)
{
    const GpuVec2 position = in_rect->position;
    const GpuVec2 size = in_rect->size;

    const GpuVec2 uv_start = in_uv_rect ? in_uv_rect->position : gpu_vec2_new(-1, -1);
    const GpuVec2 uv_size = in_uv_rect ? in_uv_rect->size : gpu_vec2_new(0, 0);

    gui_draw_quad(in_draw_data, 
		(GuiVert[4]){
			(GuiVert){
				.position = position,
				.uv = uv_start,
				.color = *in_color,
				.draw_mode = in_draw_mode,
				.glyph_index = in_glyph_index,
			},
			(GuiVert){
				.position = gpu_vec2_add(position, gpu_vec2_new(size.x, 0)),
				.uv = gpu_vec2_add(uv_start, gpu_vec2_new(uv_size.x, 0)),
				.color = *in_color,
				.draw_mode = in_draw_mode,
				.glyph_index = in_glyph_index,
			},
			(GuiVert){
				.position = gpu_vec2_add(position, gpu_vec2_new(0, size.y)),
				.uv = gpu_vec2_add(uv_start, gpu_vec2_new(0, uv_size.y)),
				.color = *in_color,
				.draw_mode = in_draw_mode,
				.glyph_index = in_glyph_index,
			},
			(GuiVert){
				.position = gpu_vec2_add(position, size),
				.uv = gpu_vec2_add(uv_start, uv_size),
				.color = *in_color,
				.draw_mode = in_draw_mode,
				.glyph_index = in_glyph_index,
			},
		}
	);
}

void gui_draw_box(GuiDrawData* const in_draw_data, const GuiRect* const in_rect, const GpuVec4* const in_color)
{
    gui_draw_box_ex(in_draw_data, in_rect, in_color, NULL, GUI_DRAW_MODE_SOLID, 0);
}

GpuVec2 recursive_bezier(const f32 t, const u32 num_points, const GpuVec2* in_points)
{
    assert(num_points > 0);

    switch (num_points)
    {
    case 1:
        return in_points[0];
    default:
        return gpu_vec2_lerp(t, recursive_bezier(t, num_points - 1, in_points), recursive_bezier(t, num_points - 1, in_points + 1));
    }
}

GpuVec2 recursive_bezier_deriv(const f32 t, const u32 num_points, const GpuVec2* in_points)
{
    assert(num_points > 0);

    switch (num_points)
    {
    case 1:
        {
            return gpu_vec2_new(0.0f, 0.0f);
        }
    default:
        {
            const GpuVec2 left = recursive_bezier(t, num_points - 1, in_points);
            const GpuVec2 right = recursive_bezier(t, num_points - 1, in_points + 1);
            return gpu_vec2_scale(gpu_vec2_sub(left, right), num_points);
        }
    }
}

static GpuVec2 gui_bezier_normal(GpuVec2 tangent)
{
    const f32 length = hypotf(tangent.x, tangent.y);
    if (length == 0.0f) { return (GpuVec2){0}; }
    return gpu_vec2_new(tangent.y / length, -tangent.x / length);
}

/* points and width in pixels, in_inv_screen_size converts the final verts to [0,1] range */
void gui_draw_bezier(GuiDrawData* const in_draw_data, const u32 num_points, GpuVec2* points, const u32 num_samples, const GpuVec4 color, const f32 width,
    const GpuVec2 in_inv_screen_size)
{
    assert(num_points > 0);
    assert(num_samples > 0);

    const f32 step_amount = 1.0f / (f32) num_samples;

    f32 current_t = 0.0f;

    for (u32 current_idx = 0; current_idx < num_samples; ++current_idx)
    {
        const f32 next_t = current_t + step_amount;

        const GpuVec2 current_pos = recursive_bezier(current_t, num_points, points);
        const GpuVec2 next_pos = recursive_bezier(next_t, num_points, points);

        const GpuVec2 current_tangent = recursive_bezier_deriv(current_t, num_points, points);
        const GpuVec2 next_tangent = recursive_bezier_deriv(next_t, num_points, points);

        const GpuVec2 current_normal = gui_bezier_normal(current_tangent);
        const GpuVec2 next_normal = gui_bezier_normal(next_tangent);

        const GpuVec2 invalid_uv = gpu_vec2_new(-1, -1);

        GpuVec2 pos_a = gpu_vec2_add(current_pos, gpu_vec2_scale(current_normal, width));
        GpuVec2 pos_b = gpu_vec2_add(current_pos, gpu_vec2_scale(current_normal, -width));

        GpuVec2 pos_c = gpu_vec2_add(next_pos, gpu_vec2_scale(next_normal, width));
        GpuVec2 pos_d = gpu_vec2_add(next_pos, gpu_vec2_scale(next_normal, -width));

        // Normalize after offsetting: [0,1] space is non-uniformly scaled, so normals computed there aren't perpendicular on screen
        GpuVec2* const quad_positions[] = {&pos_a, &pos_b, &pos_c, &pos_d};
        for (u32 i = 0; i < 4; ++i)
        {
            quad_positions[i]->x *= in_inv_screen_size.x;
            quad_positions[i]->y *= in_inv_screen_size.y;
        }

        gui_draw_quad(in_draw_data, 
			(GuiVert[4]){
				(GuiVert){
					.position = pos_a,
					.uv = invalid_uv,
					.color = color,
				},
				(GuiVert){
					.position = pos_b,
					.uv = invalid_uv,
					.color = color,
				},
				(GuiVert){
					.position = pos_c,
					.uv = invalid_uv,
					.color = color,
				},
				(GuiVert){
					.position = pos_d,
					.uv = invalid_uv,
					.color = color,
				},
			}
		);

        current_t = next_t;
    }
}

/* Same as above, but in screen-space */
void gui_bezier(GuiContext* const in_context, const u32 num_points, GpuVec2* points, const u32 num_samples, const GpuVec4 color, const f32 width)
{
    gui_draw_bezier(&in_context->draw_data, num_points, points, num_samples, color, width, gui_inverse_screen_size(in_context));
}

// TODO: Add GuiTextStyleArgs (replace GuiAlignment arg (GuiAlignment should live in style args))
void gui_make_text(GuiContext* const in_context, const char* in_text, const GuiRect* const in_bounding_rect, GuiAlignment in_alignment)
{
    if (in_bounding_rect->size.x <= 0.0f)
    {
        return;
    }

    const TTFFont* ttf = &in_context->default_font.ttf_font;
    // Glyphs are rendered from their outlines (Slug), so any size is exact
    const f32 render_size = 18.0f; // TODO: style setting
    const f32 scale = ttf_scale_for_pixel_height(ttf, render_size); // Pixels per font unit
    const size_t num_chars = strlen(in_text);

    // Measure: total text width from per-glyph advances (scaled to render size).
    f32 text_width = 0.0f;
    for (size_t i = 0; i < num_chars; ++i)
    {
        u16 advance = 0; i16 lsb = 0;
        ttf_get_glyph_hmetric(ttf, (u8)in_text[i], &advance, &lsb);
        text_width += (f32)advance * scale;
    }

    // Pen start (horizontal alignment).
    f32 pen_x;
    switch (in_alignment)
    {
        case GUI_ALIGN_CENTER:
        {
            pen_x = (in_bounding_rect->position.x + in_bounding_rect->size.x * 0.5f) - text_width * 0.5f;
            break;
        }
        case GUI_ALIGN_LEFT:
        default:
        {
            pen_x = in_bounding_rect->position.x;
            break;
        }
    }

    // Baseline (vertical placement). Line height = ascender - descender, at render size.
    const f32 asc_px = (f32)ttf->ascender * scale;
    const f32 desc_px = (f32)ttf->descender * scale;
    const f32 line_h = asc_px - desc_px;
    const f32 baseline_y = in_bounding_rect->position.y
                         + (in_bounding_rect->size.y - line_h) * 0.5f
                         + asc_px;

    // Draw each glyph with the pen model.
    // Each quad is the glyph's box grown by half a pixel so edge pixels with partial coverage still get shaded
    const f32 dilation_px = 0.5f;
    const f32 dilation_units = dilation_px / scale;
    const GpuVec2 inv_screen_size = gui_inverse_screen_size(in_context);
    for (size_t i = 0; i < num_chars; ++i)
    {
        const u8 current_char = (u8)in_text[i];
        if (current_char >= ARRAY_COUNT(ttf->glyph_outlines))
        {
            continue;
        }

        u16 advance = 0; i16 lsb = 0;
        ttf_get_glyph_hmetric(ttf, current_char, &advance, &lsb);

        const TTFGlyphOutline* outline = &ttf->glyph_outlines[current_char];
        if (outline->curve_count > 0)
        {
            const f32 width_units = (f32)(outline->x_max - outline->x_min);
            const f32 height_units = (f32)(outline->y_max - outline->y_min);

            GuiRect box_rect = gui_rect_scale(
                (GuiRect){
                    .position = { pen_x + outline->x_min * scale - dilation_px, baseline_y - outline->y_max * scale - dilation_px },
                    .size = { width_units * scale + 2.0f * dilation_px, height_units * scale + 2.0f * dilation_px },
                },
                inv_screen_size);

            // Same box in font units. Font space is y-up, so the top of the quad is y_max.
            const GuiRect glyph_rect = {
                .position = { outline->x_min - dilation_units, outline->y_max + dilation_units },
                .size = { width_units + 2.0f * dilation_units, -(height_units + 2.0f * dilation_units) },
            };

            const GpuVec4 text_color = (GpuVec4){1, 1, 1, 1}; // TODO: arg
            gui_draw_box_ex(&in_context->draw_data, &box_rect, &text_color, &glyph_rect, GUI_DRAW_MODE_GLYPH, current_char);
        }

        pen_x += (f32)advance * scale;
    }
}

void gui_text(GuiContext* const in_context, const char* in_text, GpuVec2 position, GpuVec2 size, GuiAlignment alignment)
{
    gui_make_text(in_context, in_text,
        &(GuiRect){
            .position = position,
            .size = size,
        },
        alignment);
}

// Hit-Test with previous-frame geometry: fail if we intersect with a higher z-order window OR a higher z-order window
// is moving/resizing FCS TODO: Make sure to handle is_expanded
bool gui_hit_test(const GuiContext* const in_context, const GuiRect in_rect)
{
    for (u32 i = 0; i < sb_count(in_context->prev_frame_state.open_windows); ++i)
    {
        const GuiWindow current_window = in_context->prev_frame_state.open_windows[i];
        const GuiRect window_rect = current_window.window_rect;
        const bool current_window_is_busy = current_window.is_moving || current_window.is_resizing || current_window.is_scrolling;
        if (in_rect.z_order < window_rect.z_order && (current_window_is_busy || gui_rect_intersects_point(window_rect, in_context->frame_state.mouse_pos)))
        {
            return false;
        }
    }
    return true;
}

// If in_style_args is nullptr, this button is "invisible" but can still be used for hit-testing
GuiClickState gui_make_button(
    GuiContext* const in_context, const char* in_label, const GuiRect* const in_draw_rect, const GuiRect* const in_hit_rect, const GuiButtonStyleArgs* in_style_args, const bool is_active)
{
    const GuiFrameState* const current_frame_state = &in_context->frame_state;
    const GuiFrameState* const prev_frame_state = &in_context->prev_frame_state;

    GuiRect hit_rect = *in_hit_rect; // TODO: use in_hit_rect if non-null

    bool cursor_currently_overlaps = gui_rect_intersects_point(hit_rect, current_frame_state->mouse_pos);
    bool cursor_previously_overlapped = gui_rect_intersects_point(hit_rect, prev_frame_state->mouse_pos);

    if (!gui_hit_test(in_context, hit_rect))
    {
        cursor_currently_overlaps = false;
        cursor_previously_overlapped = false;
    }

    // Held: we're over the button and holding LMB.
    // Using previous frame data to prevent drags from losing our "HELD" state
    bool button_held = cursor_previously_overlapped && prev_frame_state->mouse_buttons[0];

    // Clicked: we were previously holding this button and have now released it
    bool button_clicked = cursor_currently_overlaps && !current_frame_state->mouse_buttons[0] && cursor_previously_overlapped && prev_frame_state->mouse_buttons[0];

    // Draw held buttons as red for now
    const bool button_hovered = cursor_currently_overlaps;

    GuiClickState out_click_state = !is_active ? GUI_RELEASED : button_clicked ? GUI_CLICKED : button_held ? GUI_HELD : button_hovered ? GUI_HOVERED : GUI_RELEASED;

    if (in_style_args)
    {
        GpuVec4 button_color = gui_style_get_button_color(in_style_args, out_click_state);

        const GuiRect normalized_draw_rect = gui_rect_scale(*in_draw_rect, gui_inverse_screen_size(in_context));
        gui_draw_box(&in_context->draw_data, &normalized_draw_rect, &button_color);

        GuiRect text_rect = *in_draw_rect;
        text_rect.position.x += in_style_args->text_padding;
        text_rect.size.x -= (in_style_args->text_padding * 2.f);
        gui_make_text(in_context, in_label, &text_rect, in_style_args->text_alignment);
    }

    return out_click_state;
}

GuiClickState gui_button(GuiContext* const in_context, const char* in_label, GpuVec2 in_position, const GpuVec2 in_size)
{
    const GpuVec2 current_mouse_pos = in_context->frame_state.mouse_pos;
    const GuiRect rect = {
        .position = in_position,
        .size = in_size,
    };
    return gui_make_button(in_context, in_label, &rect, &rect, &default_button_style, true);
}

static f32 gui_remap_clamped(f32 x, f32 lo, f32 hi, f32 out_lo, f32 out_hi)
{
    if (lo == hi) { return out_lo; }
    const f32 t = CLAMP((x - lo) / (hi - lo), 0.0f, 1.0f);
    return (1.0f - t) * out_lo + t * out_hi;
}

GuiClickState gui_make_slider_f32(GuiContext* const in_context, f32* const data_ptr, const GpuVec2 in_slider_bounds, const char* in_label, const GuiRect* const in_rect, const bool is_active)
{

    GuiButtonStyleArgs slider_button_style = default_button_style;
    slider_button_style.held_color = default_button_style.hovered_color;

    GuiClickState clicked_state = gui_make_button(in_context, "", in_rect, in_rect, &slider_button_style, is_active);
    if (clicked_state == GUI_HELD)
    {
        const f32 current_mouse_x = in_context->frame_state.mouse_pos.x;
        const f32 new_value = gui_remap_clamped((current_mouse_x - in_rect->position.x) / in_rect->size.x, 0.0, 1.0, in_slider_bounds.x, in_slider_bounds.y);
        *data_ptr = new_value;
    }

    const f32 current_percent = gui_remap_clamped(*data_ptr, in_slider_bounds.x, in_slider_bounds.y, 0.0, 1.0);
    const f32 filled_width = in_rect->size.x * current_percent;
    GuiRect normalized_filled_rect = gui_rect_scale(
        (GuiRect){
            .position = in_rect->position,
            .size =
                {
                    .x = filled_width,
                    .y = in_rect->size.y,
                },
        },
        gui_inverse_screen_size(in_context));

    const GuiButtonStyleArgs slider_filled_style = {
        .released_color = default_button_style.hovered_color,
        .hovered_color = gpu_vec4_lerp(0.5, default_button_style.hovered_color, default_button_style.held_color),
        .held_color = default_button_style.held_color,
    };

    const GpuVec4 slider_filled_color = gui_style_get_button_color(&slider_filled_style, clicked_state);
    gui_draw_box(&in_context->draw_data, &normalized_filled_rect, &slider_filled_color);

    // Draw label and current value text
    const char* format_string = "%s: %.3f";
    int required_chars = snprintf(NULL, 0, format_string, in_label, *data_ptr);
    char data_as_string[required_chars];
    snprintf(data_as_string, required_chars, format_string, in_label, *data_ptr);
    gui_make_text(in_context, data_as_string, in_rect, GUI_ALIGN_CENTER);

    return clicked_state;
}

GuiClickState gui_slider_f32(GuiContext* const in_context, f32* const data_ptr, const GpuVec2 in_slider_bounds, const char* in_label, const GpuVec2 in_position, const GpuVec2 in_size)
{
    return gui_make_slider_f32(in_context, data_ptr, in_slider_bounds, in_label,
        &(GuiRect){
            .position = in_position,
            .size = in_size,
        },
        true);
}

// TODO: GuiWindowStyleArgs //TODO: Style Struct
static const f32 window_top_bar_height = 35.0f;
static const f32 window_row_padding_y = 2.5f;
static const f32 window_row_height = 35.0f;
static const f32 min_window_width = 50.0f;
static const f32 window_scrollbar_width = 20.0f;
static const f32 window_scrollbar_height = 40.0f;
static const GpuVec2 window_resize_control_size = {15.f, 15.f};
static const GpuVec4 window_color = {.2, .2, .2, .9};
static const bool window_allow_overscroll = false;

static u32 gui_visible_row_count(f32 height)
{
    const f32 available = fmaxf(0.0f, height - window_top_bar_height);
    return (u32)(available / (window_row_height + window_row_padding_y));
}

// TODO: Window z-order ideas
//  1. All windows in front of "free" controls
//  2. 'Active' Window gets drawn last
//  How? Store vertices/indices separately from free verts indices?

void gui_window_begin(GuiContext* const in_context, GuiWindow* const in_window)
{
    if (in_window->is_open)
    {
        in_window->num_controls = 0;

        GuiRect* const window_rect = &in_window->window_rect;

        // Main window area
        if (in_window->is_expanded)
        {
            const GuiRect normalized_window_rect = gui_rect_scale(*window_rect, gui_inverse_screen_size(in_context));
            gui_draw_box(&in_context->draw_data, &normalized_window_rect, &window_color);
        }

        // Top Bar
        GuiRect top_bar_rect = {
            .position = window_rect->position,
            .size =
                {
                    .x = window_rect->size.x,
                    .y = window_top_bar_height,
                },
            .z_order = window_rect->z_order,
        };

        GuiButtonStyleArgs top_bar_button_style = default_button_style;
        top_bar_button_style.text_alignment = GUI_ALIGN_LEFT;

        GuiClickState top_bar_click_state = gui_make_button(in_context, in_window->name, &top_bar_rect, &top_bar_rect, &top_bar_button_style, !in_window->is_resizing);
        if (top_bar_click_state == GUI_CLICKED)
        {
            if (in_window->is_moving)
            {
                in_window->is_moving = false;
            }
            else
            {
                in_window->is_expanded = !in_window->is_expanded;
            }
        }

        GpuVec2 mouse_pos = in_context->frame_state.mouse_pos;
        GpuVec2 prev_mouse_pos = in_context->prev_frame_state.mouse_pos;
        GpuVec2 mouse_delta = gpu_vec2_sub(mouse_pos, prev_mouse_pos);

        // Window moving
        if (in_window->is_movable)
        {
            const bool is_dragging_window = top_bar_click_state == GUI_HELD;
            if (is_dragging_window && (mouse_delta.x != 0.0f || mouse_delta.y != 0.0f))
            {
                window_rect->position = gpu_vec2_add(window_rect->position, mouse_delta);
                // TODO: make sure top-bar is always slightly visible
                in_window->is_moving = true;
            }
        }
    }
}

// Attemps to allocate space for a new control in 'in_window'. If there is space, out_rect is written and true is
// returned.
bool gui_window_compute_control_rect(GuiWindow* const in_window, GuiRect* out_rect)
{
    bool out_success = false;
    if (in_window->is_open && in_window->is_expanded)
    {
        // Store and increment control index
        const u32 control_index = in_window->num_controls++;

        // FCS TODO: Scrolling math
        const u32 first_visible_index = (u32) in_window->scroll_amount;
        const u32 max_visible_controls = gui_visible_row_count(in_window->window_rect.size.y);
        const u32 last_visible_index = first_visible_index + max_visible_controls;

        const GuiRect* const window_rect = &in_window->window_rect;
        const GpuVec2 window_pos = window_rect->position;
        const GpuVec2 window_size = window_rect->size;

        // Need padding after first element as well, so add 1 to control index to account for that
        f32 y_offset = window_pos.y + window_top_bar_height + ((window_row_height) * (f32) control_index) + (window_row_padding_y * (f32) (control_index + 1));
        y_offset -= (window_row_height + window_row_padding_y) * first_visible_index;

        if (control_index >= first_visible_index && control_index < last_visible_index)
        {
            *out_rect = (GuiRect){
                .position =
                    {
                        .x = window_pos.x,
                        .y = y_offset,
                    },
                .size =
                    {
                        .x = window_size.x,
                        .y = window_row_height,
                    },
                .z_order = window_rect->z_order,
            };
            out_success = true;
        }
    }
    return out_success;
}

GuiClickState gui_window_button(GuiContext* const in_context, GuiWindow* const in_window, const char* in_label)
{

    GuiClickState out_click_state = GUI_RELEASED;

    GuiRect button_rect;
    if (gui_window_compute_control_rect(in_window, &button_rect))
    {
		const bool should_allow_input = !in_window->is_resizing && !in_window->is_scrolling;
        out_click_state = gui_make_button(in_context, in_label, &button_rect, &button_rect, &default_button_style, should_allow_input);
    }

    return out_click_state;
}

GuiClickState gui_window_slider_f32(GuiContext* const in_context, GuiWindow* const in_window, f32* const data_ptr, const GpuVec2 in_slider_bounds, const char* in_label)
{
    GuiClickState out_click_state = GUI_RELEASED;

    GuiRect button_rect;
    if (gui_window_compute_control_rect(in_window, &button_rect))
    {
		const bool should_allow_input = !in_window->is_resizing && !in_window->is_scrolling;
        out_click_state = gui_make_slider_f32(in_context, data_ptr, in_slider_bounds, in_label, &button_rect, should_allow_input);
    }

    return out_click_state;
}

void gui_window_end(GuiContext* const in_context, GuiWindow* const in_window)
{

    if (in_window->is_open)
    {
        // Push at end so we have updated rect from any moves/resizes
        sb_push(in_context->frame_state.open_windows, *in_window);

        if (in_window->is_expanded)
        {
            GuiRect* const window_rect = &in_window->window_rect;

            GpuVec2 mouse_pos = in_context->frame_state.mouse_pos;
            GpuVec2 prev_mouse_pos = in_context->prev_frame_state.mouse_pos;
            GpuVec2 mouse_delta = gpu_vec2_sub(mouse_pos, prev_mouse_pos);

            const f32 scroll_area_length = window_rect->size.y - window_top_bar_height - window_resize_control_size.y;
            const bool has_space_for_scrollbar = scroll_area_length > window_scrollbar_height;
            if (has_space_for_scrollbar)
            { // Scrollbar FCS TODO: only draw if we need to be able to scroll

                // TODO: option to allow overscrolling
                const u32 max_visible_controls = gui_visible_row_count(window_rect->size.y);
                const f32 max_scroll_amount = (f32) MAX(0, (i32)in_window->num_controls - (window_allow_overscroll ? 1 : (i32)max_visible_controls));
                in_window->scroll_amount = CLAMP(in_window->scroll_amount, 0.0, max_scroll_amount);

                const f32 scrollbar_x = window_rect->position.x + window_rect->size.x - window_scrollbar_width;
                const f32 scrollbar_y_min = window_rect->position.y + window_top_bar_height;
                const f32 scrollbar_y_max = window_rect->position.y + window_rect->size.y - window_scrollbar_height - window_resize_control_size.y;
                const f32 scrollbar_y = gui_remap_clamped(in_window->scroll_amount, 0.0, max_scroll_amount, scrollbar_y_min, scrollbar_y_max);

                const GuiRect scrollbar_draw_rect = {
                    .position =
                        {
                            .x = scrollbar_x,
                            .y = scrollbar_y,
                        },
                    .size =
                        {
                            .x = window_scrollbar_width,
                            .y = window_scrollbar_height,
                        },
                    .z_order = window_rect->z_order,
                };

                GuiRect hit_rect = in_window->is_scrolling ? gui_make_fullscreen_rect(in_context, window_rect->z_order) : scrollbar_draw_rect;
                GuiClickState scrollbar_click_state = gui_make_button(in_context, "", &scrollbar_draw_rect, &hit_rect, &default_button_style, true);
                in_window->is_scrolling = scrollbar_click_state == GUI_HELD;
                if (in_window->is_scrolling)
                {
                    // Compute dragged amount in window-space, and use that to recompute scroll_amount
                    const f32 new_scrollbar_y = scrollbar_draw_rect.position.y + mouse_delta.y;
                    in_window->scroll_amount = gui_remap_clamped(new_scrollbar_y, scrollbar_y_min, scrollbar_y_max, 0.0, max_scroll_amount);
                }
            }

            // Resize Control (bottom right)
            if (in_window->is_resizable)
            {
                const GpuVec2 resize_control_position = gpu_vec2_sub(gpu_vec2_add(window_rect->position, window_rect->size), window_resize_control_size);

                const GuiRect resize_control_rect = {
                    .position = resize_control_position,
                    .size = window_resize_control_size,
                    .z_order = window_rect->z_order,
                };

                in_window->is_resizing = gui_make_button(in_context, "", &resize_control_rect, &resize_control_rect, &default_button_style, !in_window->is_moving) == GUI_HELD;
                if (in_window->is_resizing)
                {
                    window_rect->size = gpu_vec2_add(window_rect->size, mouse_delta);
                    window_rect->size.x = MAX(min_window_width, window_rect->size.x);
                    window_rect->size.y = MAX(window_resize_control_size.y, window_rect->size.y);

                    f32 minimum_window_height = window_top_bar_height + window_resize_control_size.y;
                    window_rect->size.y = MAX(minimum_window_height, window_rect->size.y);
                }
            }
        }

        // TODO: Copy contents of our window to in_context vert/indices arrays
    }
}

// TODO: Fix disappearing scrollbar bug (if you resize y too small)

// TODO: "active window" bring to front
