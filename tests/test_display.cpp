// Paths that need a real display: what reaches the screen after a
// minimal update, focus rings, and the keyboard coming back after the
// window lost the window system's focus. ctest runs this binary inside a
// private Xvfb (tests/run-xvfb.sh); without DISPLAY every test skips.
#include "harness.h"
#include "display.h"

#include "fltk-omarchy/anim.h"
#include "fltk-omarchy/app.h"
#include "fltk-omarchy/collection.h"
#include "fltk-omarchy/dialog.h"
#include "fltk-omarchy/columns.h"
#include "fltk-omarchy/i18n.h"
#include "fltk-omarchy/icons.h"
#include "fltk-omarchy/paint.h"
#include "fltk-omarchy/menu.h"
#include "fltk-omarchy/scroll.h"
#include "fltk-omarchy/shell.h"
#include "fltk-omarchy/text.h"
#include "fltk-omarchy/theme.h"
#include "fltk-omarchy/widgets.h"
#include "fltk-omarchy/window.h"

#include <FL/Fl.H>
#include <FL/Fl_Image_Surface.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Window.H>
#include <FL/fl_draw.H>

#include <algorithm>
#include <cstring>
#include <vector>

using namespace fo;

namespace {

class Rows : public Collection {
public:
  Rows(int x, int y, int w, int h) : Collection(x, y, w, h) {}
  int n = 8;
  int count() const override { return n; }
  std::string item_text(int i) const override { return "item " + std::to_string(i); }
  void draw_item(int, int, int, int, int, const ItemState &) override {} // only the ring shows
};

void send_key(Fl_Widget *w, int k, const char *text = "") {
  Fl::e_keysym = k;
  Fl::e_state = 0;
  Fl::e_text = const_cast<char *>(text);
  Fl::e_length = int(std::strlen(text));
  w->handle(FL_KEYBOARD);
}

// Bright text pixels in a rectangle of the window.
int bright_pixels(Fl_Window *win, int x, int y, int w, int h, Rgb text) {
  int n = 0;
  for (int yy = y; yy < y + h; ++yy)
    for (int xx = x; xx < x + w; ++xx)
      if (fo_test::near(fo_test::pixel(win, xx, yy), text, 90))
        ++n;
  return n;
}

} // namespace

TEST(display_textfield_minimal_update_erases_old_text) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(0);
  Window win(420, 80);
  auto *field = new TextField(20, 20, 380, 38);
  win.end();
  fo_test::show(&win);
  field->take_focus();
  field->value("WWWWWWWWWW");
  field->insert_position(field->size());
  win.redraw();
  fo_test::settle();
  Rgb text = theme().bright_foreground();
  fl_font(field->textfont(), field->textsize());
  int start = field->x() + 12;
  int full = int(fl_width("WWWWWWWWWW"));
  int kept = int(fl_width("WWWWW"));
  CHECK(bright_pixels(&win, start + kept + 6, field->y() + 8, full - kept - 6, field->h() - 16, text) > 20);
  // Deleting with the keyboard redraws only what changed (a minimal update).
  for (int i = 0; i < 5; ++i)
    send_key(field, FL_BackSpace);
  fo_test::settle();
  CHECK_STR(field->value(), "WWWWW");
  CHECK_EQ(bright_pixels(&win, start + kept + 6, field->y() + 8, full - kept - 6, field->h() - 16, text), 0);

  // Sensitivity: without a box Fl_Input_ erases nothing and the deleted
  // glyphs stay on screen, which is the regression this test guards.
  field->box(FL_NO_BOX);
  field->value("WWWWWWWWWW");
  field->insert_position(field->size());
  win.redraw();
  fo_test::settle();
  for (int i = 0; i < 5; ++i)
    send_key(field, FL_BackSpace);
  fo_test::settle();
  CHECK(bright_pixels(&win, start + kept + 6, field->y() + 8, full - kept - 6, field->h() - 16, text) > 20);
  win.hide();
  anim::set_enabled(-1);
}

TEST(display_scroll_area_preserves_textfield_on_minimal_update) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(0);
  Window win(440, 100);
  auto *area = new ScrollArea(0, 0, 440, 100);
  auto *content = new Fl_Group(0, 0, 440, 100);
  content->box(FL_NO_BOX);
  auto *field = new TextField(20, 20, 380, 38);
  content->end();
  area->end();
  win.end();
  fo_test::show(&win);
  field->take_focus();
  field->value("WWWWW.md");
  field->insert_position(5);
  win.redraw();
  fo_test::settle();
  Rgb text = theme().bright_foreground(), accent = theme().accent();
  fl_font(field->textfont(), field->textsize());
  int start = field->x() + 12;
  int prefix = int(fl_width("WWWW"));
  CHECK(bright_pixels(&win, start, field->y() + 8, prefix, field->h() - 16, text) > 20);
  CHECK(fo_test::near(fo_test::pixel(&win, field->x() + 50, field->y()), accent, 40));

  // Typing triggers Fl_Input_::minimal_update (FL_DAMAGE_EXPOSE on the field,
  // FL_DAMAGE_CHILD on ScrollArea). ScrollArea must not wipe the field's frame
  // or the untouched leading text.
  send_key(field, 's', "s");
  fo_test::settle();
  CHECK_STR(field->value(), "WWWWWs.md");
  CHECK(bright_pixels(&win, start, field->y() + 8, prefix, field->h() - 16, text) > 20);
  CHECK(fo_test::near(fo_test::pixel(&win, field->x() + 50, field->y()), accent, 40));
  win.hide();
  anim::set_enabled(-1);
}

TEST(display_collection_focus_ring_on_selected) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(0);
  Window win(400, 300);
  auto *c = new Rows(0, 0, 400, 300);
  win.end();
  fo_test::show(&win);
  c->reload(true);
  c->take_focus();
  set_focus_visible(true);
  c->set_current(0); // selected cursor
  Rgb accent = theme().accent(), bg = theme().background();
  // Item 0 sits at (12, 12, 376, 32) in a list: the ring is its outline
  // (the items draw nothing). A 1 px frame may be blended with the
  // background, so look for an accent-tinted pixel: warmer than the
  // background, the way the yellow accent is.
  auto ring_at_top = [&] {
    win.redraw();
    fo_test::settle();
    for (int y = 10; y <= 14; ++y)
      if (fo_test::tinted(fo_test::pixel(&win, 200, y), bg, accent))
        return true;
    return false;
  };
  CHECK(Fl::focus() == c);
  CHECK(ring_at_top()); // default: the ring shows on a selected cursor
  c->focus_ring_on_selected(false);
  CHECK(!ring_at_top()); // the item shows its own selection
  c->select(0, false);
  CHECK(ring_at_top()); // an unselected cursor still gets the ring
  set_focus_visible(false);
  c->select(0, true);
  c->focus_ring_on_selected(true);
  CHECK(!ring_at_top()); // no ring while the mouse is in use
  win.hide();
  anim::set_enabled(-1);
}

TEST(display_window_restores_focus_after_losing_it) {
  if (!fo_test::have_display())
    return;
  if (!fo_test::have_xtest()) {
    std::printf("  skip: XTest is not available\n");
    return;
  }
  anim::set_enabled(0);
  Window a(10, 10, 400, 300, "a");
  auto *first = new CheckBox(10, 10, 200, 24, "First"); // a sidebar-like first child
  auto *files = new Rows(0, 40, 400, 260);
  a.end();
  Fl_Window b(500, 10, 200, 100, "b");
  new Fl_Input(10, 10, 180, 30);
  b.end();
  fo_test::show(&a);
  fo_test::show(&b);
  files->reload(true);
  fo_test::focus_window(&a);
  files->take_focus();
  fo_test::settle();
  CHECK(Fl::focus() == files);
  // The last key FLTK saw is an arrow: when the focus comes back, an
  // Fl_Group then skips its saved focus and picks its first child.
  fo_test::press_key(FL_Down);
  CHECK_EQ(files->current(), 1);
  // Another window takes the window system's focus...
  fo_test::focus_window(&b);
  CHECK(!a.contains(Fl::focus()));
  // ... and gives it back; the next arrow goes to the files, not to the
  // window's first child.
  fo_test::focus_window(&a);
  fo_test::press_key(FL_Down);
  CHECK(Fl::focus() == files);
  CHECK(Fl::focus() != first);
  CHECK_EQ(files->current(), 2);
  fo_test::press_key(FL_Down);
  CHECK_EQ(files->current(), 3);

  // Wayland compositors (and some X window managers) give the focus back
  // with the key that brought it: FL_FOCUS arrives while FLTK's last key
  // is an arrow, so a plain Fl_Group would pick its first child.
  Fl::focus(nullptr); // the window lost the focus
  Fl::e_keysym = FL_Down;
  Fl::e_state = 0;
  Fl::handle(FL_FOCUS, &a);
  CHECK(Fl::focus() == files);
  // A key that reaches the window while nothing in it has the keyboard
  // goes to the widget that had it.
  Fl::focus(nullptr);
  Fl::e_keysym = FL_Down;
  Fl::e_text = const_cast<char *>("");
  Fl::e_length = 0;
  Fl::handle(FL_KEYDOWN, &a);
  CHECK(Fl::focus() == files);
  CHECK_EQ(files->current(), 4);
  b.hide();
  a.hide();
  anim::set_enabled(-1);
}

namespace {

void move(PopupMenu *m, int x, int y) {
  Fl::e_x = x;
  Fl::e_y = y;
  Fl::e_state = 0;
  m->handle(FL_MOVE);
}

void center_of(PopupMenu *m, int card, int index, int &x, int &y) {
  int ix = 0, iy = 0, iw = 0, ih = 0;
  m->item_rect(card, index, ix, iy, iw, ih);
  x = ix + iw / 2;
  y = iy + ih / 2;
}

// Hovers entry 1 ("Sort by") until its submenu opens.
void open_sort(PopupMenu *m) {
  int x, y;
  center_of(m, 0, 1, x, y);
  move(m, x - 20, y);
  move(m, x, y);
  fo_test::settle((anim::ms::SUBMENU_OPEN + 100) / 1000.0);
}

} // namespace

TEST(display_menu_submenu_aim_grace) {
  if (!fo_test::have_display())
    return;
  Window win(800, 600);
  win.end();
  fo_test::show(&win);
  std::vector<MenuItem> items = {
      {"Open"},
      {"Sort by", "", nullptr, {{"Name"}, {"Size"}, {"Modified"}}},
      {"Rename"},
      {"Delete"},
      {"Properties"},
  };
  PopupMenu *m = PopupMenu::open_at(&win, 100, 100, items);
  open_sort(m);
  CHECK_EQ(m->depth(), 2);
  CHECK_EQ(m->highlighted(0), 1);
  int cx, cy, cw, ch, sx, sy, sw, sh;
  m->card_rect(0, cx, cy, cw, ch);
  m->card_rect(1, sx, sy, sw, sh);
  CHECK(sx > cx); // opened to the right
  int x1, y1, x2, y2;
  center_of(m, 0, 1, x1, y1);
  center_of(m, 0, 2, x2, y2);

  // Diagonally toward the submenu across "Rename": it stays open.
  move(m, cx + cw - 40, y1);
  move(m, cx + cw - 8, y2 - 10);
  CHECK_EQ(m->depth(), 2);
  CHECK_EQ(m->highlighted(0), 1);
  // Into the submenu: its entries take the pointer.
  int nx, ny;
  center_of(m, 1, 1, nx, ny);
  move(m, nx, ny);
  CHECK_EQ(m->depth(), 2);
  CHECK_EQ(m->highlighted(1), 1);
  CHECK_EQ(m->highlighted(0), 1);

  // Settling on "Rename" instead: after the grace it takes over.
  move(m, x1, y1);
  move(m, cx + cw - 40, y1);
  move(m, cx + cw - 8, y2 - 10);
  CHECK_EQ(m->depth(), 2);
  fo_test::settle((anim::ms::SUBMENU_AIM + 120) / 1000.0);
  CHECK_EQ(m->depth(), 1);
  CHECK_EQ(m->highlighted(0), 2);

  // Moving away from the submenu closes it at once.
  open_sort(m);
  CHECK_EQ(m->depth(), 2);
  move(m, cx + 30, y2);
  CHECK_EQ(m->depth(), 1);
  CHECK_EQ(m->highlighted(0), 2);

  // A key during the grace wins over the pointer.
  open_sort(m);
  move(m, cx + cw - 40, y1);
  move(m, cx + cw - 8, y2 - 10);
  send_key(m, FL_Escape); // closes the submenu
  fo_test::settle((anim::ms::SUBMENU_AIM + 120) / 1000.0);
  CHECK_EQ(m->depth(), 1);
  CHECK_EQ(m->highlighted(0), 1); // still on "Sort by", not "Rename"
  m->close();
  fo_test::settle();
  win.hide();
}

namespace {
int brightness(Rgb c) { return int(c.r) + int(c.g) + int(c.b); }
bool is_child(Window &w, Fl_Widget *c) { return w.find(c) < w.children(); }
} // namespace

TEST(display_layers_fade_out_on_close) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(1);
  anim::freeze();
  Window win(600, 400);
  win.end();
  fo_test::show(&win);
  Rgb bg = fo_test::pixel(&win, 5, 5);
  int answered = 0;
  Dialog *d = Dialog::confirm(&win, "Delete?", "It goes for good.", "Delete", [&](bool) { ++answered; });
  anim::advance(anim::ms::POPUP_IN + 20);
  win.redraw();
  fo_test::settle();
  Rgb dim = fo_test::pixel(&win, 5, 5); // the scrim, fully shown
  CHECK(brightness(dim) < brightness(bg) - 15);

  Fl_Widget_Tracker alive(d);
  d->cancel();
  CHECK_EQ(answered, 1);
  // Closed at once for the app: not modal, not on top, no events...
  CHECK(!win.modal_open());
  CHECK(win.top_layer() == nullptr);
  CHECK(d->closing_out());
  CHECK(!d->takesevents());
  CHECK(!d->is_open());
  // ... but still drawn while it fades out.
  CHECK(is_child(win, d));
  anim::advance(15);
  win.redraw();
  fo_test::settle();
  CHECK(!alive.deleted() && is_child(win, d));
  Rgb mid = fo_test::pixel(&win, 5, 5);
  CHECK(brightness(mid) > brightness(dim));
  CHECK(brightness(mid) < brightness(bg));
  // Done: removed and deleted, the window shows through again.
  anim::advance(anim::ms::POPUP_OUT);
  fo_test::settle(0.2);
  CHECK(alive.deleted());
  CHECK(fo_test::near(fo_test::pixel(&win, 5, 5), bg, 2));

  // Toasts and the help overlay fade out the same way.
  Toast *t = Toast::show(&win, "Copied", 0);
  Fl_Widget_Tracker toast(t);
  anim::advance(anim::ms::POPUP_IN + 20);
  fo_test::settle();
  t->close();
  CHECK(!toast.deleted() && t->closing_out());
  anim::advance(anim::ms::POPUP_OUT + 20);
  fo_test::settle(0.2);
  CHECK(toast.deleted());
  HelpOverlay *h = HelpOverlay::show(&win, {{"?", "Help"}});
  Fl_Widget_Tracker help(h);
  anim::advance(anim::ms::POPUP_IN + 20);
  fo_test::settle();
  send_key(h, FL_Escape);
  CHECK(!help.deleted() && h->closing_out());
  // Closing again while it fades is a no-op.
  h->close();
  anim::advance(anim::ms::POPUP_OUT + 20);
  fo_test::settle(0.2);
  CHECK(help.deleted());

  // A dialog closed while still fading in fades out from where it was.
  Dialog *q = Dialog::confirm(&win, "Again?", "", "Yes", nullptr);
  Fl_Widget_Tracker quick(q);
  anim::advance(10);
  q->cancel();
  CHECK(!quick.deleted());
  anim::advance(anim::ms::POPUP_OUT / 2);
  fo_test::settle(0.2);
  CHECK(quick.deleted());

  // With animations off they go at once.
  anim::set_enabled(0);
  Dialog *e = Dialog::confirm(&win, "Now?", "", "Yes", nullptr);
  e->cancel();
  CHECK(!is_child(win, e));
  fo_test::settle();
  anim::resume();
  anim::set_enabled(-1);
  win.hide();
}

TEST(display_columns_keyboard_and_clicks) {
  if (!fo_test::have_display())
    return;
  if (!fo_test::have_xtest()) {
    std::printf("  skip: XTest is not available\n");
    return;
  }
  anim::set_enabled(0);
  Window win(10, 10, 600, 300, "columns");
  auto *view = new ColumnView(0, 0, 600, 300);
  view->end();
  win.end();
  view->column_width(250);
  std::vector<Rows *> cols;
  for (int i = 0; i < 4; ++i) {
    cols.push_back(new Rows(0, 0, 10, 10));
    cols.back()->reload(true);
    view->add_column(cols.back());
  }
  fo_test::show(&win);
  fo_test::focus_window(&win);
  view->set_active(3);
  fo_test::settle();
  CHECK(Fl::focus() == cols[3]);
  CHECK_NEAR(view->offset_x(), 4 * 251 - 600, 0.5);
  // Real key presses: the list leaves Left to its parents, the view moves.
  fo_test::press_key(FL_Left);
  fo_test::press_key(FL_Left);
  CHECK(Fl::focus() == cols[1]);
  CHECK_EQ(view->active(), 1);
  // Column 1 starts at 251 in the strip: scrolled into view.
  CHECK(view->offset_x() <= 251 + 0.5);
  CHECK_EQ(cols[1]->x(), 251 - int(view->offset_x()));
  // Up and Down still move inside the column.
  fo_test::press_key(FL_Down);
  CHECK_EQ(cols[1]->current(), 1);
  // A click in another column makes it the active one.
  fo_test::click(&win, cols[2]->x() + 60, 30);
  CHECK(Fl::focus() == cols[2]);
  CHECK_EQ(view->active(), 2);
  win.hide();
  anim::set_enabled(-1);
}

namespace {
struct RtlScope {
  RtlScope() { i18n::set_language("ar"); }
  ~RtlScope() { i18n::set_language(""); }
};

class IconRows : public Collection {
public:
  IconRows(int x, int y, int w, int h) : Collection(x, y, w, h) {}
  int count() const override { return 3; }
  void draw_item(int, int x, int y, int w, int h, const ItemState &s) override {
    draw_row(x, y, w, h, s, "folder", "", "", theme().accent());
  }
};

// Non-background pixels in a column strip of a row.
int ink(Fl_Window *win, int x0, int x1, int y0, int y1) {
  Rgb bg = theme().background();
  int n = 0;
  for (int y = y0; y < y1; y += 2)
    for (int x = x0; x < x1; ++x)
      if (!fo_test::near(fo_test::pixel(win, x, y), bg, 12))
        ++n;
  return n;
}
} // namespace

TEST(display_rtl_rows_breadcrumbs_and_menus) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(0);
  RtlScope rtl;
  Window win(600, 400);
  auto *rows = new IconRows(0, 0, 600, 120);
  auto *crumbs = new Breadcrumbs(20, 140, 560, 40);
  win.end();
  fo_test::show(&win);
  rows->reload(true);
  rows->clear_selection();
  win.redraw();
  fo_test::settle();
  // Row 0 is at y 12..44: the icon is drawn at the right end, not the left.
  CHECK(ink(&win, 600 - 12 - 40, 600 - 12, 14, 42) > 10);
  CHECK_EQ(ink(&win, 12, 12 + 40, 14, 42), 0);

  // Breadcrumbs: the trail starts at the right edge.
  int went = -1;
  crumbs->segments({{"~", "/home/me"}, {"Pictures", "/home/me/Pictures"}, {"Lisbon", "/l"}});
  crumbs->on_navigate([&](int i) { went = i; });
  Fl::e_x = crumbs->x() + crumbs->w() - 4;
  Fl::e_y = crumbs->y() + 20;
  crumbs->handle(FL_RELEASE);
  CHECK_EQ(went, 0);
  went = -1;
  Fl::e_x = crumbs->x() + 4;
  crumbs->handle(FL_RELEASE);
  CHECK_EQ(went, -1); // nothing at the left end of a short trail

  // Menus open to the left of the pointer, submenus too, and Left opens
  // a submenu.
  std::vector<MenuItem> items = {{"Open"}, {"Sort by", "", nullptr, {{"Name"}, {"Size"}}}, {"Rename"}};
  PopupMenu *m = PopupMenu::open_at(&win, 580, 60, items);
  int cx, cy, cw, ch;
  CHECK(m->card_rect(0, cx, cy, cw, ch));
  CHECK_EQ(cx + cw, 580);
  send_key(m, FL_Down);
  send_key(m, FL_Down);
  CHECK_EQ(m->highlighted(0), 1);
  send_key(m, FL_Right); // closes nothing, opens nothing
  CHECK_EQ(m->depth(), 1);
  send_key(m, FL_Left);
  CHECK_EQ(m->depth(), 2);
  int sx, sy, sw, sh;
  CHECK(m->card_rect(1, sx, sy, sw, sh));
  CHECK(sx + sw <= cx + 2);
  send_key(m, FL_Right); // back out
  CHECK_EQ(m->depth(), 1);
  m->close();
  fo_test::settle();
  win.hide();
  anim::set_enabled(-1);
}

// Files' tab drag: past 5 px the tab is dragged, the drop point follows the
// halves of the tab under the pointer, and the move is asked on release.
TEST(display_tab_strip_drag_reorders_on_release) {
  if (!fo_test::have_display())
    return;
  if (!fo_test::have_xtest()) {
    std::printf("  skip: XTest is not available\n");
    return;
  }
  anim::set_enabled(0);
  Window win(10, 10, 700, 120, "tabs");
  auto *strip = new TabStrip(0, 40, 700, 32);
  win.end();
  strip->tabs({"alpha", "beta", "gamma"}, 0);
  std::vector<std::pair<int, int>> moves;
  int selected = -1;
  strip->on_reorder([&](int from, int to) { moves.push_back({from, to}); });
  strip->on_select([&](int i) { selected = i; });
  fo_test::show(&win);
  int x0, w0, x2, w2;
  CHECK(strip->tab_rect(0, x0, w0));
  CHECK(strip->tab_rect(2, x2, w2));
  // Dragged onto the right half of "gamma": it goes last (remove, then insert).
  fo_test::drag(&win, x0 + 20, 56, x2 + w2 - 30, 56);
  CHECK_EQ(int(moves.size()), 1);
  if (!moves.empty()) {
    CHECK_EQ(moves[0].first, 0);
    CHECK_EQ(moves[0].second, 2);
  }
  CHECK_EQ(selected, -1); // a drag is not a click
  CHECK_EQ(strip->drop_at(), -1);
  // A short travel is a click; leaving the strip cancels the drop.
  fo_test::drag(&win, x2 + 20, 56, x2 + 22, 57);
  CHECK_EQ(selected, 2);
  fo_test::drag(&win, x2 + 20, 56, x0 + 10, 110);
  CHECK_EQ(int(moves.size()), 1);
  win.hide();
  anim::set_enabled(-1);
}

// Files' free header: a press there moves the window (Xvfb has no window
// manager, so the window follows the drag itself); controls keep theirs.
TEST(display_window_moves_from_its_move_area) {
  if (!fo_test::have_display())
    return;
  if (!fo_test::have_xtest()) {
    std::printf("  skip: XTest is not available\n");
    return;
  }
  Window win(100, 100, 400, 200, "move");
  win.end();
  bool pressed_control = false;
  win.move_area([&](int x, int y) {
    if (y >= 58)
      return false;
    if (x >= 300) { // a control: the area leaves it out
      pressed_control = true;
      return false;
    }
    return true;
  });
  fo_test::show(&win);
  const int x0 = win.x_root(), y0 = win.y_root();
  fo_test::drag(&win, 100, 20, 160, 50);
  fo_test::settle(0.2);
  CHECK_EQ(win.x_root() - x0, 60);
  CHECK_EQ(win.y_root() - y0, 30);
  CHECK(!win.moving());
  // Below the header and on a control nothing moves.
  const int x1 = win.x_root(), y1 = win.y_root();
  fo_test::drag(&win, 100, 120, 150, 150);
  fo_test::drag(&win, 320, 20, 360, 40);
  fo_test::settle(0.2);
  CHECK(pressed_control);
  CHECK_EQ(win.x_root(), x1);
  CHECK_EQ(win.y_root(), y1);
  // Outside a press, begin_move() refuses.
  CHECK(!win.begin_move());
  win.hide();
}

TEST(display_theme_overrides_sit_over_the_followed_theme) {
  // Files' "Bordes de la interfaz" and "Tema" preferences.
  Palette p;
  p.colors["accent"] = Rgb(0x11, 0x22, 0x33);
  Theme followed(p);
  followed.set_radius(6);
  set_theme(followed);
  theme_overrides(-1, false);
  CHECK(theme().accent() == Rgb(0x11, 0x22, 0x33));
  CHECK_EQ(theme().radius(), 6);
  theme_overrides(0, false); // Square
  CHECK_EQ(theme().radius(), 0);
  theme_overrides(8, true); // Rounded, Tokyo Night as a local view
  CHECK_EQ(theme().radius(), 8);
  CHECK(!theme().from_omarchy());
  CHECK(theme().accent() == Theme().accent());
  theme_overrides(-1, false); // back to the live theme and its rounding
  CHECK(theme().from_omarchy());
  CHECK(theme().accent() == Rgb(0x11, 0x22, 0x33));
  CHECK_EQ(theme().radius(), 6);
}

TEST(toolbar_overflow_column_opens_held_and_chooses) {
  if (!fo_test::have_display())
    return;
  anim::set_enabled(0);
  Window win(640, 400);
  auto *bar = new ToolBar(0, 10, 400, 36);
  auto *crumbs = new Breadcrumbs(10, 300, 90, 34);
  win.end();
  fo_test::show(&win);
  int chosen = -1;
  std::vector<ToolBar::Item> items;
  for (int i = 0; i < 6; ++i) {
    ToolBar::Item it{"grid", "Item " + std::to_string(i), "", i == 3, true, [&chosen, i] { chosen = i; }};
    it.priority = 10 - i;
    it.group = i >= 2 && i <= 4 ? 1 : 0;
    items.push_back(it);
  }
  bar->items(items);
  CHECK(!bar->overflowing());
  bar->fit_width(160); // 4 slots: three kept and the overflow
  CHECK(bar->overflowing());
  CHECK(bar->folded(2) && bar->folded(3) && bar->folded(4));
  CHECK(bar->preferred_width() <= 160);
  CHECK(!bar->folded(5)); // a lone button that fits outlives the group
  // A folded item anchors menus to the overflow button.
  int ox, oy, ow, oh, ix, iy, iw, ih;
  CHECK(bar->overflow_rect(ox, oy, ow, oh));
  CHECK(bar->item_rect(3, ix, iy, iw, ih));
  CHECK_EQ(ix, ox);
  CHECK(bar->open_overflow(true));
  CHECK(bar->overflow_open());
  ToolDrawer *d = bar->drawer();
  CHECK(d != nullptr);
  CHECK(d->held());
  CHECK(win.modal_open());
  CHECK_EQ(d->entries().size(), size_t(3));
  CHECK_EQ(d->highlighted(), 1); // starts on the item that is on
  // Down, then Enter: the third folded item runs and the column closes.
  Fl::e_keysym = FL_Down;
  d->handle(FL_KEYBOARD);
  CHECK_EQ(d->highlighted(), 2);
  Fl::e_keysym = FL_Enter;
  d->handle(FL_KEYBOARD);
  CHECK_EQ(chosen, 4);
  CHECK(!bar->overflow_open());
  CHECK(!win.modal_open());
  // Esc closes without a choice.
  chosen = -1;
  bar->open_overflow(true);
  Fl::e_keysym = FL_Escape;
  bar->drawer()->handle(FL_KEYBOARD);
  CHECK(!bar->overflow_open());
  CHECK_EQ(chosen, -1);
  // Room again: nothing folds and an open column would close.
  bar->open_overflow(false);
  bar->fit_width(0);
  CHECK(!bar->overflowing());
  CHECK(!bar->overflow_open());
  // Held from the keyboard and drawn: the card shows under the overflow button.
  bar->fit_width(160);
  bar->open_overflow(true);
  win.redraw();
  fo_test::settle();
  int cx, cy, cw, ch;
  bar->drawer()->card(cx, cy, cw, ch);
  CHECK(cy >= oy + oh);
  CHECK(ink(&win, cx + 4, cx + cw - 4, cy + 6, cy + ch - 6) > 50);
  bar->close_overflow();
  Fl::e_keysym = 0;

  // A narrow path: the current folder keeps a chip with its name in it,
  // never an empty accent chip.
  crumbs->segments({{"~", "/home/me"}, {"Documents", "/home/me/Documents"}, {"Projects", "/p"},
                    {"A rather long folder name", "/p/x"}});
  win.redraw();
  fo_test::settle();
  CHECK_EQ(crumbs->first_visible(), 3);
  // The chip is the accent and its text the background color: count text.
  int letters = 0, chip = 0;
  for (int y = 300 + 11; y < 300 + 23; ++y)
    for (int x = 10 + 6; x < 10 + 84; ++x) {
      Rgb c = fo_test::pixel(&win, x, y);
      chip += fo_test::near(c, theme().accent(), 30);
      letters += fo_test::near(c, theme().background(), 40);
    }
  CHECK(chip > 200);
  CHECK(letters > 15);
}


TEST(display_folio_icons_and_folder_draw_ink) {
  if (!fo_test::have_display())
    return;
  icon::set_style(icon::Style::Folio);
  struct Canvas : Fl_Widget {
    Canvas() : Fl_Widget(0, 0, 400, 200) {}
    void draw() override {
      paint::fill(0, 0, 400, 200, theme().background());
      icon::draw("folder", 10, 10, 24, theme().foreground());
      icon::draw("search", 50, 10, 24, theme().foreground()); // Lucide in Folio's stroke
      icon::draw_folder(100, 10, 128, 92, theme().lighter_background(), theme().accent(), 1.5);
    }
  };
  Window win(400, 200);
  new Canvas();
  win.end();
  fo_test::show(&win);
  win.redraw();
  fo_test::settle();
  CHECK(ink(&win, 10, 34, 10, 34) > 10);
  CHECK(ink(&win, 50, 74, 10, 34) > 10);
  // The folder: filled card plus the accent edge.
  CHECK(fo_test::near(fo_test::pixel(&win, 164, 60), theme().lighter_background(), 12));
  CHECK(fo_test::tinted(fo_test::pixel(&win, 105, 60), theme().background(), theme().accent()) ||
        fo_test::near(fo_test::pixel(&win, 105, 60), theme().accent(), 40));
  icon::set_style(icon::Style::Files);
}

// A frame callback whose owner is deleted before the frame (a sidebar closed
// mid-animation) must never run: it would touch freed memory.
TEST(display_cancelled_frame_calls_do_not_run) {
  if (!fo_test::have_display())
    return;
  static int ran_a = 0, ran_b = 0;
  int a = 0, b = 0;
  ran_a = ran_b = 0;
  anim::request_frame([](void *) { ++ran_a; }, &a);
  anim::request_frame([](void *) { ++ran_b; }, &b);
  anim::cancel_frame(&a);
  fo_test::settle(0.1);
  CHECK_EQ(ran_a, 0);
  CHECK_EQ(ran_b, 1);
  // Cancelled from inside the same frame, by an earlier call.
  static void *victim = nullptr;
  ran_a = ran_b = 0;
  victim = &b;
  anim::request_frame([](void *) { ++ran_a; anim::cancel_frame(victim); }, &a);
  anim::request_frame([](void *) { ++ran_b; }, &b);
  fo_test::settle(0.1);
  CHECK_EQ(ran_a, 1);
  CHECK_EQ(ran_b, 0);
}

namespace {

const char *const kTextSamples[] = {"photo 1.webp", "Ñandú – informe final.pdf", "fi ffl => != café", "العربية שלום.txt",
                                    "日本語 🎉.png", "mixed العربية 中文 ไทย हिन्दी end", "e\xCC\x81 combining a\xCC\x8A", "tab\there", "bad \xE9\xFF bytes.txt",
                                    "a rather long file name that must be cut somewhere.tar.gz"};
constexpr int kSampleH = 24;

// What text::draw() must look like: the same string through fl_draw().
void reference_text(const std::string &s, int x, int y, int w, int h, Rgb color, Fl_Font font, int sz) {
  const std::string cut = text::elide_end(s, w, text::fltk_measure(font, sz));
  fl_font(font, sz);
  fl_color(color.fl());
  fl_draw(cut.c_str(), int(cut.size()), x, y + (h + fl_height()) / 2 - fl_descent());
}

void draw_samples(bool reference, int w) {
  int y = 0;
  for (const char *s : kTextSamples)
    for (int sz : {11, 13}) {
      if (reference)
        reference_text(s, 5, y, w, kSampleH, theme().foreground(), text::REGULAR, sz);
      else
        text::draw(s, 5, y, w, kSampleH, theme().foreground(), text::REGULAR, sz);
      y += kSampleH;
    }
}

constexpr int kSamplesH = kSampleH * 2 * int(sizeof kTextSamples / sizeof *kTextSamples);

std::vector<uchar> surface_samples(bool reference) {
  Fl_Image_Surface surface(260, kSamplesH);
  Fl_Surface_Device::push_current(&surface);
  paint::fill(0, 0, 260, kSamplesH, theme().background());
  draw_samples(reference, 250);
  Fl_RGB_Image *img = surface.image();
  Fl_Surface_Device::pop_current();
  std::vector<uchar> out;
  if (img)
    out.assign(img->array, img->array + size_t(img->ld() ? img->ld() : img->w() * img->d()) * size_t(img->h()));
  delete img;
  return out;
}

} // namespace

// Text drawn from the glyph cache is, to the pixel, the text fl_draw() puts
// on screen: at every scale, from the first drawing and from the cache.
TEST(display_cached_text_matches_fl_draw) {
  if (!fo_test::have_display())
    return;
  struct Canvas : Fl_Widget {
    bool reference = false;
    std::vector<uchar> shot;
    Canvas() : Fl_Widget(0, 0, 260, kSamplesH) {}
    void draw() override {
      paint::fill(0, 0, 260, kSamplesH, theme().background());
      draw_samples(reference, 250);
    }
  };
  Window win(260, kSamplesH);
  auto *c = new Canvas();
  win.end();
  fo_test::show(&win);
  auto capture = [&](bool reference) {
    c->reference = reference;
    win.redraw();
    fo_test::settle();
    Fl_RGB_Image *img = fl_capture_window(&win, 0, 0, 260, kSamplesH);
    std::vector<uchar> out;
    if (img)
      out.assign(img->array, img->array + size_t(img->ld() ? img->ld() : img->w() * img->d()) * size_t(img->h()));
    delete img;
    return out;
  };
  const float before = Fl::screen_scale(0);
  for (float scale : {1.0f, 1.5f, 2.0f}) {
    Fl::screen_scale(0, scale);
    fo_test::settle();
    const std::vector<uchar> want = capture(true);
    CHECK(!want.empty());
    CHECK(std::count(want.begin(), want.end(), want[0]) < std::ptrdiff_t(want.size())); // not blank
    CHECK(capture(false) == want);
    CHECK(capture(false) == want);
  }
  Fl::screen_scale(0, before);
  fo_test::settle();
  // A drag image is another surface: the text must land there.
  CHECK(surface_samples(false) == surface_samples(true));
}

TEST(display_text_width_matches_fl_width) {
  if (!fo_test::have_display())
    return;
  // No window is being drawn: measuring can't depend on one.
  for (const char *s : kTextSamples)
    for (int sz : {11, 13}) {
      const double want = text::fltk_measure(text::REGULAR, sz)(s, int(std::strlen(s)));
      CHECK(text::width(s, text::REGULAR, sz) == want);
      CHECK(text::width(s, text::REGULAR, sz) == want);
    }
}
