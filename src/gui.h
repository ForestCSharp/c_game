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
    bool lmb_pressed;
    bool lmb_pressed_with_ctrl;
    bool ctrl_down;
    bool escape_pressed;
    char typed_chars[32];
    u32 typed_chars_len;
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
    GUI_ALIGN_RIGHT,
} GuiAlignment;

typedef struct GuiButtonStyleArgs
{
    GpuVec4 released_color;
    GpuVec4 hovered_color;
    GpuVec4 held_color;
    GuiAlignment text_alignment;
    f32 text_padding;
} GuiButtonStyleArgs;

typedef struct GuiStyle
{
    GuiButtonStyleArgs button;
    GpuVec4 panel, text, muted_text, accent, track;
    f32 text_size, detail_size;
    f32 inset, gap, row_height, title_height, scrollbar_width;
} GuiStyle;

static const GuiStyle gui_default_style = {
    .button = {
        .released_color = {0.188f, 0.227f, 0.267f, 1},
        .hovered_color = {0.263f, 0.314f, 0.357f, 1},
        .held_color = {0.176f, 0.302f, 0.310f, 1},
        .text_alignment = GUI_ALIGN_CENTER,
        .text_padding = 8,
    },
    .panel = {0.125f, 0.149f, 0.176f, 0.96f},
    .text = {0.925f, 0.945f, 0.957f, 1},
    .muted_text = {0.690f, 0.745f, 0.784f, 1},
    .accent = {0.388f, 0.784f, 0.706f, 1},
    .track = {0.337f, 0.400f, 0.439f, 1},
    .text_size = 16, .detail_size = 14,
    .inset = 12, .gap = 4, .row_height = 36, .title_height = 32, .scrollbar_width = 4,
};

typedef struct GuiContext
{
    GuiFrameState frame_state;
    GuiFrameState prev_frame_state;
    GuiDrawData draw_data; //FCS TODO: we need one of these per frame-in-flight...

    GuiStyle style;
    f32* dragged_slider;
    f32* editing_slider;
    char edit_buffer[32];
    u32 edit_len;
    bool edit_select_all;
    bool edit_seen_this_frame;
    bool mouse_captured;
    GuiFont default_font;
} GuiContext;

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
        .style = gui_default_style,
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

    if (!in_context->prev_frame_state.mouse_buttons[0]) { in_context->dragged_slider = NULL; }
    if (in_context->editing_slider && !in_context->edit_seen_this_frame)
    {
        in_context->editing_slider = NULL;
    }
    in_context->edit_seen_this_frame = false;
    in_context->mouse_captured = false;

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

// Layout uses window coordinates. Only drawing primitives need normalized positions.
static GuiRect gui_rect(f32 x, f32 y, f32 width, f32 height)
{
    return (GuiRect){ .position = {x, y}, .size = {width, height} };
}

static GuiRect gui_inset_x(GuiRect rect, f32 inset)
{
    rect.position.x += inset;
    rect.size.x -= 2 * inset;
    return rect;
}

static void gui_fill_rect(GuiContext* context, GuiRect rect, GpuVec4 color)
{
    if (rect.size.x <= 0 || rect.size.y <= 0) { return; }
    if (gui_rect_intersects_point(rect, context->frame_state.mouse_pos))
    {
        context->mouse_captured = true;
    }
    rect = gui_rect_scale(rect, gui_inverse_screen_size(context));
    gui_draw_box(&context->draw_data, &rect, &color);
}

static bool gui_wants_mouse(const GuiContext* context)
{
    return context->mouse_captured || context->dragged_slider != NULL;
}

static bool gui_wants_keyboard(const GuiContext* context)
{
    return context->editing_slider != NULL;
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

static void gui_draw_text(GuiContext* in_context, const char* in_text, const GuiRect* in_bounding_rect,
    GuiAlignment in_alignment, f32 render_size, GpuVec4 text_color)
{
    if (in_bounding_rect->size.x <= 0.0f)
    {
        return;
    }

    const TTFFont* ttf = &in_context->default_font.ttf_font;
    // Glyphs are rendered from their outlines (Slug), so any size is exact
    const f32 scale = ttf_scale_for_pixel_height(ttf, render_size); // Pixels per font unit
    size_t num_chars = strlen(in_text);

    // Measure: total text width from per-glyph advances (scaled to render size).
    f32 text_width = 0.0f;
    for (size_t i = 0; i < num_chars; ++i)
    {
        u16 advance = 0; i16 lsb = 0;
        ttf_get_glyph_hmetric(ttf, (u8)in_text[i], &advance, &lsb);
        const f32 next_width = text_width + (f32)advance * scale;
        if (next_width > in_bounding_rect->size.x)
        {
            num_chars = i;
            break;
        }
        text_width = next_width;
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
        case GUI_ALIGN_RIGHT:
            pen_x = in_bounding_rect->position.x + in_bounding_rect->size.x - text_width;
            break;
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

            gui_draw_box_ex(&in_context->draw_data, &box_rect, &text_color, &glyph_rect, GUI_DRAW_MODE_GLYPH, current_char);
        }

        pen_x += (f32)advance * scale;
    }
}

void gui_make_text(GuiContext* context, const char* label, const GuiRect* rect, GuiAlignment alignment)
{
    gui_draw_text(context, label, rect, alignment, context->style.text_size, context->style.text);
}

// Split the row so long labels cannot draw over their values in narrow windows.
static void gui_label_value(GuiContext* context, GuiRect row, f32 value_width,
    const char* label, const char* value, GpuVec4 label_color, GpuVec4 value_color, f32 font_size)
{
    const f32 width = fminf(row.size.x, value_width);
    GuiRect value_rect = gui_rect(row.position.x + row.size.x - width, row.position.y, width, row.size.y);
    row.size.x -= width + context->style.gap;
    gui_draw_text(context, label, &row, GUI_ALIGN_LEFT, font_size, label_color);
    gui_draw_text(context, value, &value_rect, GUI_ALIGN_RIGHT, font_size, value_color);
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
// is moving/resizing
bool gui_hit_test(const GuiContext* const in_context, const GuiRect in_rect)
{
    for (u32 i = 0; i < sb_count(in_context->prev_frame_state.open_windows); ++i)
    {
        const GuiWindow current_window = in_context->prev_frame_state.open_windows[i];
        GuiRect window_rect = current_window.window_rect;
        if (!current_window.is_expanded) { window_rect.size.y = in_context->style.title_height; }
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

    const bool button_hovered = cursor_currently_overlaps;

    GuiClickState out_click_state = (!is_active || in_context->dragged_slider) ? GUI_RELEASED : button_clicked ? GUI_CLICKED : button_held ? GUI_HELD : button_hovered ? GUI_HOVERED : GUI_RELEASED;
    if (out_click_state != GUI_RELEASED) { in_context->mouse_captured = true; }

    if (in_style_args)
    {
        GpuVec4 button_color = gui_style_get_button_color(in_style_args, out_click_state);

        gui_fill_rect(in_context, *in_draw_rect, button_color);

        GuiRect text_rect = gui_inset_x(*in_draw_rect, in_style_args->text_padding);
        gui_make_text(in_context, in_label, &text_rect, in_style_args->text_alignment);
    }

    return out_click_state;
}

GuiClickState gui_button(GuiContext* const in_context, const char* in_label, GpuVec2 in_position, const GpuVec2 in_size)
{
    const GuiRect rect = {
        .position = in_position,
        .size = in_size,
    };
    return gui_make_button(in_context, in_label, &rect, &rect, &in_context->style.button, true);
}

static GuiClickState gui_toggle(GuiContext* context, const char* label, bool* enabled, GuiRect rect, bool active)
{
    const GuiStyle* style = &context->style;
    GuiClickState state = gui_make_button(context, "", &rect, &rect, &style->button, active);
    if (state == GUI_CLICKED) { *enabled = !*enabled; }
    GuiRect content = gui_inset_x(rect, style->inset);
    gui_label_value(context, content, style->text_size * 2, label, *enabled ? "On" : "Off",
        style->text, *enabled ? style->accent : style->muted_text, style->text_size);
    return state;
}

static f32 gui_remap_clamped(f32 x, f32 lo, f32 hi, f32 out_lo, f32 out_hi)
{
    if (lo == hi) { return out_lo; }
    const f32 t = CLAMP((x - lo) / (hi - lo), 0.0f, 1.0f);
    return (1.0f - t) * out_lo + t * out_hi;
}

static bool gui_commit_slider_edit(GuiContext* context, f32* data_ptr)
{
    context->editing_slider = NULL;
    if (context->edit_select_all || context->edit_len == 0) { return false; }
    char* end_ptr = NULL;
    const f32 parsed = strtof(context->edit_buffer, &end_ptr);
    if (end_ptr != context->edit_buffer && isfinite(parsed))
    {
        *data_ptr = parsed;
        return true;
    }
    return false;
}

GuiClickState gui_make_slider_f32(GuiContext* const in_context, f32* const data_ptr, const GpuVec2 in_slider_bounds, const char* in_label, const GuiRect* const in_rect, const bool is_active)
{
    const GuiStyle* style = &in_context->style;
    GuiRect content = gui_inset_x(*in_rect, style->inset);
    GuiClickState state = gui_make_button(in_context, "", in_rect, in_rect, NULL, is_active);

    const bool cursor_overlaps = gui_rect_intersects_point(*in_rect, in_context->frame_state.mouse_pos)
        && gui_hit_test(in_context, *in_rect);
    const bool lmb_just_pressed = in_context->frame_state.lmb_pressed
        || (in_context->frame_state.mouse_buttons[0] && !in_context->prev_frame_state.mouse_buttons[0]);
    const bool is_ctrl_click = in_context->frame_state.ctrl_down || in_context->frame_state.lmb_pressed_with_ctrl;
    bool just_entered_edit = false;

    if (is_active && cursor_overlaps && lmb_just_pressed && !in_context->dragged_slider)
    {
        if (is_ctrl_click)
        {
            in_context->editing_slider = data_ptr;
            in_context->dragged_slider = NULL;
            snprintf(in_context->edit_buffer, sizeof(in_context->edit_buffer), "%.6g", *data_ptr);
            in_context->edit_len = (u32)strlen(in_context->edit_buffer);
            in_context->edit_select_all = true;
            in_context->edit_seen_this_frame = true;
            just_entered_edit = true;
        }
        else if (in_context->editing_slider != data_ptr)
        {
            in_context->dragged_slider = data_ptr;
        }
    }

    if (in_context->editing_slider == data_ptr)
    {
        in_context->edit_seen_this_frame = true;
        in_context->mouse_captured = true;

        if (in_context->frame_state.escape_pressed)
        {
            in_context->editing_slider = NULL;
            state = GUI_RELEASED;
        }
        else if (lmb_just_pressed && !just_entered_edit && !gui_rect_intersects_point(*in_rect, in_context->frame_state.mouse_pos))
        {
            if (gui_commit_slider_edit(in_context, data_ptr)) { state = GUI_CLICKED; }
        }
        else
        {
            for (u32 i = 0; i < in_context->frame_state.typed_chars_len; ++i)
            {
                const char ch = in_context->frame_state.typed_chars[i];
                if (ch == '\n')
                {
                    if (gui_commit_slider_edit(in_context, data_ptr)) { state = GUI_CLICKED; }
                    break;
                }
                if (ch == '\b')
                {
                    if (in_context->edit_select_all)
                    {
                        in_context->edit_len = 0;
                        in_context->edit_buffer[0] = '\0';
                        in_context->edit_select_all = false;
                    }
                    else if (in_context->edit_len > 0)
                    {
                        in_context->edit_buffer[--in_context->edit_len] = '\0';
                    }
                    continue;
                }

                const bool is_digit = (ch >= '0' && ch <= '9');
                const bool is_sign = (ch == '-' || ch == '+');
                const bool is_dot = (ch == '.');
                if (!is_digit && !is_sign && !is_dot) { continue; }

                if (in_context->edit_select_all)
                {
                    in_context->edit_len = 0;
                    in_context->edit_buffer[0] = '\0';
                    in_context->edit_select_all = false;
                }
                if (is_sign && in_context->edit_len > 0) { continue; }
                if (is_dot && strchr(in_context->edit_buffer, '.') != NULL) { continue; }
                if (in_context->edit_len + 1 < (u32)sizeof(in_context->edit_buffer))
                {
                    in_context->edit_buffer[in_context->edit_len++] = ch;
                    in_context->edit_buffer[in_context->edit_len] = '\0';
                }
            }
        }
    }

    if (is_active && in_context->dragged_slider == data_ptr && in_context->editing_slider != data_ptr && !is_ctrl_click)
    {
        state = in_context->frame_state.mouse_buttons[0] ? GUI_HELD : GUI_CLICKED;
        *data_ptr = gui_remap_clamped(in_context->frame_state.mouse_pos.x,
            content.position.x, content.position.x + content.size.x, in_slider_bounds.x, in_slider_bounds.y);
    }

    const bool is_editing = (in_context->editing_slider == data_ptr);
    if (is_editing)
    {
        state = cursor_overlaps ? GUI_HOVERED : GUI_RELEASED;
    }
    gui_fill_rect(in_context, *in_rect, is_editing ? style->button.held_color : gui_style_get_button_color(&style->button, state));

    char value[40];
    if (is_editing)
    {
        snprintf(value, sizeof(value), "%s|", in_context->edit_buffer);
    }
    else
    {
        snprintf(value, sizeof(value), "%.3f", *data_ptr);
    }
    GuiRect caption = content;
    caption.size.y -= 11;
    gui_label_value(in_context, caption, style->detail_size * 4, in_label, value,
        style->text, is_editing ? style->accent : style->text, style->detail_size);

    const f32 left = content.position.x;
    const f32 right = left + content.size.x;
    const f32 y = content.position.y + content.size.y - 8;
    if (is_editing)
    {
        gui_fill_rect(in_context, gui_rect(left, y - 1, content.size.x, 2), style->accent);
    }
    else
    {
        const bool bipolar = in_slider_bounds.x < 0 && in_slider_bounds.y > 0;
        const f32 origin = bipolar ? gui_remap_clamped(0, in_slider_bounds.x, in_slider_bounds.y, left, right) : left;
        const f32 thumb = gui_remap_clamped(*data_ptr, in_slider_bounds.x, in_slider_bounds.y, left, right);
        gui_fill_rect(in_context, gui_rect(left, y - 1, content.size.x, 2), style->track);
        gui_fill_rect(in_context, gui_rect(fminf(origin, thumb), y - 1, fabsf(thumb - origin), 2), style->accent);
        if (bipolar) { gui_fill_rect(in_context, gui_rect(origin - 1, y - 3, 2, 6), style->muted_text); }
        gui_fill_rect(in_context, gui_rect(thumb - 2, y - 4, 4, 8), style->accent);
    }
    return state;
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

static u32 gui_visible_row_count(const GuiStyle* style, f32 height)
{
    const f32 available = fmaxf(0, height - style->title_height - 2 * style->inset + style->gap);
    return (u32)(available / (style->row_height + style->gap));
}

// TODO: Window z-order ideas
//  1. All windows in front of "free" controls
//  2. 'Active' Window gets drawn last
//  How? Store vertices/indices separately from free verts indices?

void gui_window_begin(GuiContext* const in_context, GuiWindow* const in_window)
{
    if (in_window->is_open)
    {
        const GuiStyle* style = &in_context->style;
        const u32 visible = gui_visible_row_count(style, in_window->window_rect.size.y);
        in_window->scroll_amount = fminf(in_window->scroll_amount, fmaxf(0, (f32)in_window->num_controls - visible));
        in_window->num_controls = 0;

        GuiRect* const window_rect = &in_window->window_rect;

        // Main window area
        if (in_window->is_expanded)
        {
            gui_fill_rect(in_context, *window_rect, style->panel);
        }

        // Top Bar
        GuiRect top_bar_rect = {
            .position = window_rect->position,
            .size =
                {
                    .x = window_rect->size.x,
                    .y = style->title_height,
                },
            .z_order = window_rect->z_order,
        };

        GuiButtonStyleArgs title_style = style->button;
        title_style.text_alignment = GUI_ALIGN_LEFT;
        title_style.text_padding = style->inset + 16;
        GuiClickState top_bar_click_state = gui_make_button(in_context, in_window->name, &top_bar_rect, &top_bar_rect, &title_style, !in_window->is_resizing);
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

        // A small disclosure triangle points toward the expanded content.
        const f32 x = top_bar_rect.position.x + style->inset;
        const f32 y = top_bar_rect.position.y + top_bar_rect.size.y * 0.5f;
        const GpuVec2 inv = gui_inverse_screen_size(in_context);
        const GpuVec2 tip = in_window->is_expanded ? gpu_vec2_new(x + 4, y + 3) : gpu_vec2_new(x + 7, y);
        const GpuVec2 base = in_window->is_expanded ? gpu_vec2_new(x + 8, y - 3) : gpu_vec2_new(x, y + 4);
        GuiVert vertices[3] = {
            {.position = {x * inv.x, (y - (in_window->is_expanded ? 3 : 4)) * inv.y}, .color = style->muted_text},
            {.position = {tip.x * inv.x, tip.y * inv.y}, .color = style->muted_text},
            {.position = {base.x * inv.x, base.y * inv.y}, .color = style->muted_text},
        };
        gui_draw_tri(&in_context->draw_data, vertices);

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
static bool gui_window_compute_control_rect(const GuiStyle* style, GuiWindow* window, GuiRect* rect)
{
    if (!window->is_open || !window->is_expanded) { return false; }
    const u32 index = window->num_controls++;
    const u32 first = (u32)window->scroll_amount;
    const u32 count = gui_visible_row_count(style, window->window_rect.size.y);
    if (index < first || index - first >= count) { return false; }

    *rect = gui_inset_x(window->window_rect, style->inset);
    rect->position.y += style->title_height + style->inset + (index - first) * (style->row_height + style->gap);
    rect->size.y = style->row_height;
    return true;
}

GuiClickState gui_window_button(GuiContext* const in_context, GuiWindow* const in_window, const char* in_label)
{

    GuiClickState out_click_state = GUI_RELEASED;

    GuiRect button_rect;
    if (gui_window_compute_control_rect(&in_context->style, in_window, &button_rect))
    {
		const bool should_allow_input = !in_window->is_resizing && !in_window->is_scrolling;
        out_click_state = gui_make_button(in_context, in_label, &button_rect, &button_rect, &in_context->style.button, should_allow_input);
    }

    return out_click_state;
}

static GuiClickState gui_window_button_highlighted(GuiContext* const in_context, GuiWindow* const in_window, const char* in_label, bool highlighted)
{
    GuiClickState out_click_state = GUI_RELEASED;
    GuiRect button_rect;
    if (gui_window_compute_control_rect(&in_context->style, in_window, &button_rect))
    {
        const bool should_allow_input = !in_window->is_resizing && !in_window->is_scrolling;
        GuiButtonStyleArgs style = in_context->style.button;
        if (highlighted)
        {
            style.released_color = in_context->style.button.held_color;
            style.hovered_color = in_context->style.accent;
        }
        out_click_state = gui_make_button(in_context, in_label, &button_rect, &button_rect, &style, should_allow_input);
    }
    return out_click_state;
}

static void gui_window_label(GuiContext* context, GuiWindow* window, const char* label, const char* value)
{
    GuiRect rect;
    if (gui_window_compute_control_rect(&context->style, window, &rect))
    {
        const GuiStyle* style = &context->style;
        GuiRect content = gui_inset_x(rect, style->inset * 0.5f);
        gui_label_value(context, content, content.size.x * 0.55f, label, value,
            style->muted_text, style->text, style->detail_size);
    }
}

static void gui_window_toggle(GuiContext* context, GuiWindow* window, const char* label, bool* enabled)
{
    GuiRect rect;
    if (gui_window_compute_control_rect(&context->style, window, &rect))
    {
        gui_toggle(context, label, enabled, rect, !window->is_resizing && !window->is_scrolling);
    }
}

GuiClickState gui_window_slider_f32(GuiContext* const in_context, GuiWindow* const in_window, f32* const data_ptr, const GpuVec2 in_slider_bounds, const char* in_label)
{
    GuiClickState out_click_state = GUI_RELEASED;

    GuiRect button_rect;
    if (gui_window_compute_control_rect(&in_context->style, in_window, &button_rect))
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
        if (in_window->is_moving || in_window->is_resizing || in_window->is_scrolling)
        {
            in_context->mouse_captured = true;
        }
        // Push at end so we have updated rect from any moves/resizes
        sb_push(in_context->frame_state.open_windows, *in_window);

        if (in_window->is_expanded)
        {
            GuiRect* const window_rect = &in_window->window_rect;

            GpuVec2 mouse_pos = in_context->frame_state.mouse_pos;
            GpuVec2 prev_mouse_pos = in_context->prev_frame_state.mouse_pos;
            GpuVec2 mouse_delta = gpu_vec2_sub(mouse_pos, prev_mouse_pos);

            const GuiStyle* style = &in_context->style;
            const u32 visible = gui_visible_row_count(style, window_rect->size.y);
            const f32 max_scroll = fmaxf(0, (f32)in_window->num_controls - visible);
            in_window->scroll_amount = CLAMP(in_window->scroll_amount, 0, max_scroll);
            if (max_scroll > 0 && visible > 0)
            {
                // The thumb lives inside the right inset, with the full gutter available for grabbing it.
                const f32 top = window_rect->position.y + style->title_height + style->inset;
                const f32 height = window_rect->size.y - style->title_height - 2 * style->inset;
                const f32 thumb_height = fmaxf(style->inset, height * visible / in_window->num_controls);
                const f32 travel = height - thumb_height;
                const f32 offset = travel * in_window->scroll_amount / max_scroll;
                GuiRect gutter = gui_rect(window_rect->position.x + window_rect->size.x - style->inset,
                    top + offset, style->inset, thumb_height);
                gutter.z_order = window_rect->z_order;
                GuiRect hit = in_window->is_scrolling ? gui_make_fullscreen_rect(in_context, gutter.z_order) : gutter;
                GuiClickState state = gui_make_button(in_context, "", &gutter, &hit, NULL, !in_window->is_resizing);
                in_window->is_scrolling = state == GUI_HELD;
                if (in_window->is_scrolling)
                {
                    in_window->scroll_amount = gui_remap_clamped(offset + mouse_delta.y, 0, travel, 0, max_scroll);
                }
                GuiRect thumb = gui_inset_x(gutter, (style->inset - style->scrollbar_width) * 0.5f);
                gui_fill_rect(in_context, thumb, state == GUI_RELEASED ? style->track : style->muted_text);
            }
            else
            {
                in_window->is_scrolling = false;
            }

            // Resize Control (bottom right)
            if (in_window->is_resizable)
            {
                const GpuVec2 window_resize_control_size = gpu_vec2_new(style->inset, style->inset);
                const GpuVec2 resize_control_position = gpu_vec2_sub(gpu_vec2_add(window_rect->position, window_rect->size), window_resize_control_size);

                const GuiRect resize_control_rect = {
                    .position = resize_control_position,
                    .size = window_resize_control_size,
                    .z_order = window_rect->z_order,
                };

                GuiClickState state = gui_make_button(in_context, "", &resize_control_rect, &resize_control_rect, NULL, !in_window->is_moving);
                in_window->is_resizing = state == GUI_HELD;
                const GpuVec4 grip_color = state == GUI_RELEASED ? style->track : style->muted_text;
                const f32 x = resize_control_position.x + style->inset - 4;
                const f32 y = resize_control_position.y + style->inset - 4;
                gui_fill_rect(in_context, gui_rect(x - 5, y, 7, 2), grip_color);
                gui_fill_rect(in_context, gui_rect(x, y - 5, 2, 5), grip_color);
                if (in_window->is_resizing)
                {
                    window_rect->size = gpu_vec2_add(window_rect->size, mouse_delta);
                    window_rect->size.x = fmaxf(120, window_rect->size.x);
                    window_rect->size.y = fmaxf(style->title_height + style->row_height + 2 * style->inset, window_rect->size.y);
                }
            }
        }

        // TODO: Copy contents of our window to in_context vert/indices arrays
    }
}

// TODO: "active window" bring to front
