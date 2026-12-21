#include <stdio.h>
#include <string.h>
#include "recompui.h"
extern int g_calls; extern int g_maxdepth; extern unsigned long g_next;
extern void stub_note(const char*, const char*);
RecompuiContext recompui_create_context() { g_calls++; return ++g_next; }
void recompui_open_context(RecompuiContext context) { g_calls++; return; }
void recompui_close_context(RecompuiContext context) { g_calls++; return; }
RecompuiResource recompui_context_root(RecompuiContext context) { g_calls++; return ++g_next; }
void recompui_show_context(RecompuiContext context) { g_calls++; return; }
void recompui_hide_context(RecompuiContext context) { g_calls++; return; }
void recompui_set_context_captures_input(RecompuiContext context, int captures_input) { g_calls++; return; }
void recompui_set_context_captures_mouse(RecompuiContext context, int captures_mouse) { g_calls++; return; }
RecompuiResource recompui_create_style(RecompuiContext context) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_element(RecompuiContext context, RecompuiResource parent) { g_calls++; return ++g_next; }
RecompuiResource recompui_destroy_element(RecompuiResource parent, RecompuiResource element) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_button(RecompuiContext context, RecompuiResource parent, const char* text, RecompuiButtonStyle style) { g_calls++; stub_note("recompui_create_button", text); return ++g_next; }
RecompuiResource recompui_create_label(RecompuiContext context, RecompuiResource parent, const char* text, RecompuiLabelStyle label_style) { g_calls++; stub_note("recompui_create_label", text); return ++g_next; }
RecompuiResource recompui_create_textinput(RecompuiContext context, RecompuiResource parent) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_passwordinput(RecompuiContext context, RecompuiResource parent) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_labelradio(RecompuiContext context, RecompuiResource parent,
    const char** options, unsigned long num_options) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_slider(RecompuiContext context, RecompuiResource parent,
    RecompuiSliderType type, float min_value, float max_value, float step, float initial_value) { g_calls++; return ++g_next; }
RecompuiResource recompui_create_imageview(RecompuiContext context, RecompuiResource parent, RecompuiTextureHandle texture) { g_calls++; return ++g_next; }
void recompui_set_visibility(RecompuiResource id, RecompuiVisibility visibility) { g_calls++; return; }
void recompui_set_position(RecompuiResource id, RecompuiPosition position) { g_calls++; return; }
void recompui_set_left(RecompuiResource id, float left, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_top(RecompuiResource id, float top, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_right(RecompuiResource id, float right, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_bottom(RecompuiResource id, float bottom, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_width_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_height(RecompuiResource id, float height, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_height_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_min_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_min_height(RecompuiResource id, float height, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_max_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_max_height(RecompuiResource id, float height, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_padding(RecompuiResource id, float padding, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_padding_left(RecompuiResource id, float padding, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_padding_top(RecompuiResource id, float padding, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_padding_right(RecompuiResource id, float padding, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_padding_bottom(RecompuiResource id, float padding, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin(RecompuiResource id, float margin, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin_left(RecompuiResource id, float margin, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin_top(RecompuiResource id, float margin, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin_right(RecompuiResource id, float margin, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin_bottom(RecompuiResource id, float margin, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_margin_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_margin_left_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_margin_top_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_margin_right_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_margin_bottom_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_border_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_left_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_top_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_right_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_bottom_width(RecompuiResource id, float width, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_radius(RecompuiResource id, float radius, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_top_left_radius(RecompuiResource id, float radius, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_top_right_radius(RecompuiResource id, float radius, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_bottom_left_radius(RecompuiResource id, float radius, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_border_bottom_right_radius(RecompuiResource id, float radius, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_background_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_border_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_border_left_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_border_top_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_border_right_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_border_bottom_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_color(RecompuiResource id, const RecompuiColor* color) { g_calls++; return; }
void recompui_set_cursor(RecompuiResource id, RecompuiCursor cursor) { g_calls++; return; }
void recompui_set_opacity(RecompuiResource id, float opacity) { g_calls++; return; }
void recompui_set_display(RecompuiResource id, RecompuiDisplay display) { g_calls++; return; }
void recompui_set_justify_content(RecompuiResource id, RecompuiJustifyContent justify_content) { g_calls++; return; }
void recompui_set_flex_grow(RecompuiResource id, float grow) { g_calls++; return; }
void recompui_set_flex_shrink(RecompuiResource id, float shrink) { g_calls++; return; }
void recompui_set_flex_basis_auto(RecompuiResource id) { g_calls++; return; }
void recompui_set_flex_basis(RecompuiResource id, float basis, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_flex_direction(RecompuiResource id, RecompuiFlexDirection flex_direction) { g_calls++; return; }
void recompui_set_align_items(RecompuiResource id, RecompuiAlignItems align_items) { g_calls++; return; }
void recompui_set_overflow(RecompuiResource id, RecompuiOverflow overflow) { g_calls++; return; }
void recompui_set_overflow_x(RecompuiResource id, RecompuiOverflow overflow) { g_calls++; return; }
void recompui_set_overflow_y(RecompuiResource id, RecompuiOverflow overflow) { g_calls++; return; }
void recompui_set_text(RecompuiResource id, const char* text) { g_calls++; stub_note("recompui_set_text", text); return; }
void recompui_set_font_size(RecompuiResource id, float size, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_letter_spacing(RecompuiResource id, float spacing, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_line_height(RecompuiResource id, float height, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_font_style(RecompuiResource id, RecompuiFontStyle style) { g_calls++; return; }
void recompui_set_font_weight(RecompuiResource id, unsigned long weight) { g_calls++; return; }
void recompui_set_text_align(RecompuiResource id, RecompuiTextAlign text_align) { g_calls++; return; }
void recompui_set_gap(RecompuiResource id, float size, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_row_gap(RecompuiResource id, float size, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_column_gap(RecompuiResource id, float size, RecompuiUnit unit) { g_calls++; return; }
void recompui_set_drag(RecompuiResource id, RecompuiDrag drag) { g_calls++; return; }
void recompui_set_tab_index(RecompuiResource id, RecompuiTabIndex focus) { g_calls++; return; }
unsigned long recompui_get_input_value_u32(RecompuiResource id) { g_calls++; return ++g_next; }
float recompui_get_input_value_float(RecompuiResource id) { g_calls++; return ++g_next; }
char* recompui_get_input_text(RecompuiResource id) { g_calls++; return (void*)0; }
void recompui_set_input_value_u32(RecompuiResource id, unsigned long val) { g_calls++; return; }
void recompui_set_input_value_float(RecompuiResource id, float val) { g_calls++; return; }
void recompui_set_input_text(RecompuiResource id, const char* text) { g_calls++; stub_note("recompui_set_input_text", text); return; }
void recompui_set_nav_auto(RecompuiResource id, RecompuiNavDirection direction) { g_calls++; return; }
void recompui_set_nav_none(RecompuiResource id, RecompuiNavDirection direction) { g_calls++; return; }
void recompui_set_nav(RecompuiResource id, RecompuiNavDirection direction, RecompuiResource target_id) { g_calls++; return; }
RecompuiTextureHandle recompui_create_texture_rgba32(void* data, unsigned long width, unsigned long height) { g_calls++; return ++g_next; }
void recompui_destroy_texture(RecompuiTextureHandle texture) { g_calls++; return; }
void recompui_set_imageview_texture(RecompuiResource id, RecompuiTextureHandle texture) { g_calls++; return; }
void recompui_register_callback(RecompuiResource id, RecompuiEventHandler* handler, void* userdata) { g_calls++; return; }
