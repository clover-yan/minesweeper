#include <gtk/gtk.h>

#define ROWS 10
#define COLS 10
#define QUEUE_SIZE 1000
#define MINE_COUNT 15
#define TIMER_INTERVAL_MS 1000

// #define ENABLE_DEBUG_MODE
#define USE_STYLESHEET
#define HANDLE_FIRST_CLICK
#define ENABLE_CELEBRATION
#define ENABLE_RANDOM_MODE

typedef enum {
	MARK_NONE = 0,
	MARK_FLAG,
	MARK_QUESTION
} MarkState;

typedef struct AppState AppState;

typedef struct {
	GtkWidget *button;
	char content;      /* 'B' for mine, '0'..'8' for counts */
	gboolean revealed;
	MarkState mark;
	int row;
	int col;
	AppState *state;
} Cell;

Cell *queue[QUEUE_SIZE];

struct AppState {
	Cell cells[ROWS][COLS];
	GtkWidget *window;
	GtkWidget *root;
	GtkWidget *mine_label;
	GtkWidget *flag_label;
	GtkWidget *status_label;
#ifdef ENABLE_RANDOM_MODE
	GtkWidget *progress_bar;
#endif
	GtkWidget *grid;
#ifdef HANDLE_FIRST_CLICK
	gboolean is_first_click;
#endif
	int flagged;
	int safe_remaining;
	int mines;
	gboolean ended;
};

static const int neighbor_dirs[8][2] = {
	{ -1, -1 }, { -1, 0 }, { -1, 1 },
	{ 0, -1 },             { 0, 1 },
	{ 1, -1 },  { 1, 0 },  { 1, 1 }
};

#ifdef ENABLE_CELEBRATION
static gboolean close_and_destroy(gpointer user_data) {
	GtkWidget *widget = GTK_WIDGET(user_data);
	if (!GTK_IS_WINDOW(widget)) {
		return FALSE;
	}
	gtk_window_close(GTK_WINDOW(widget));
	return FALSE;
}

static gboolean on_key_pressed(GtkEventControllerKey *controller, guint keyval, guint keycode, GdkModifierType state, gpointer user_data) {
	(void)controller;
	(void)keyval;
	(void)keycode;
	(void)state;
	close_and_destroy(GTK_WIDGET(user_data));
	return TRUE;
}

static void celebrate(AppState *state, const char *message) {
	GtkWidget *popup = gtk_window_new();
	gtk_window_set_transient_for(GTK_WINDOW(popup), GTK_WINDOW(state->window));
	gtk_window_set_modal(GTK_WINDOW(popup), TRUE);
	gtk_window_set_decorated(GTK_WINDOW(popup), FALSE);

	GtkWidget *label = gtk_label_new(message);

	gtk_widget_add_css_class(popup, "transparent-window");
	gtk_widget_add_css_class(label, "spinning-label");

	gtk_window_set_child(GTK_WINDOW(popup), label);
	gtk_window_present(GTK_WINDOW(popup));

	GtkEventController *key_ctrl = gtk_event_controller_key_new();
	g_signal_connect(key_ctrl, "key-pressed", G_CALLBACK(on_key_pressed), popup);
	gtk_widget_add_controller(popup, key_ctrl);

	g_timeout_add(2000, close_and_destroy, popup);
}
#endif

static void update_flag_label(AppState *state) {
	gchar text[32];
	g_snprintf(text, sizeof(text), "🚩 %d", state->flagged);
	gtk_label_set_text(GTK_LABEL(state->flag_label), text);
}

static void set_status(AppState *state, const char *text) {
	gtk_label_set_text(GTK_LABEL(state->status_label), text);
}

static void update_mine_label(AppState *state) {
	gchar text[32];
	g_snprintf(text, sizeof(text), "💣 %d", state->mines);
	gtk_label_set_text(GTK_LABEL(state->mine_label), text);
}

static gboolean in_bounds(int r, int c) {
	return r >= 0 && r < ROWS && c >= 0 && c < COLS;
}

static void clear_board(AppState *state) {
	state->flagged = 0;
	state->ended = FALSE;
#ifdef HANDLE_FIRST_CLICK
	state->is_first_click = TRUE;
#endif
	state->mines = MINE_COUNT;
	state->safe_remaining = ROWS * COLS - state->mines;
	update_flag_label(state);
	update_mine_label(state);
	set_status(state, "🙂 游戏中");

	for (int r = 0; r < ROWS; r++) {
		for (int c = 0; c < COLS; c++) {
			Cell *cell = &state->cells[r][c];
			cell->content = '0';
			cell->revealed = FALSE;
			cell->mark = MARK_NONE;
			gtk_button_set_label(GTK_BUTTON(cell->button), "　");
			gtk_widget_set_sensitive(cell->button, TRUE);
		}
	}
}

static void sprinkle_mines(AppState *state) {
	int placed = 0;
	g_random_set_seed((guint32)g_get_monotonic_time());
	while (placed < state->mines) {
		int r = g_random_int_range(0, ROWS);
		int c = g_random_int_range(0, COLS);
		Cell *cell = &state->cells[r][c];
		if (cell->content == 'B') {
			continue;
		}
		cell->content = 'B';
		placed++;
	}
}

static void compute_counts(AppState *state) {
	for (int r = 0; r < ROWS; r++) {
		for (int c = 0; c < COLS; c++) {
			Cell *cell = &state->cells[r][c];
			if (cell->content == 'B') {
				continue;
			}

			int count = 0;
			for (int i = 0; i < 8; i++) {
				int nr = r + neighbor_dirs[i][0];
				int nc = c + neighbor_dirs[i][1];
				if (!in_bounds(nr, nc)) {
					continue;
				}
				if (state->cells[nr][nc].content == 'B') {
					count++;
				}
			}
			cell->content = (char)('0' + count);
		}
	}
}

static void show_number(Cell *cell) {
	char buf[4];
	gtk_widget_set_sensitive(cell->button, FALSE);
	if (cell->content == '0') {
		buf[0] = ' ';
		buf[1] = '\0';
		gtk_button_set_label(GTK_BUTTON(cell->button), buf);
		return;
	}
	buf[0] = cell->content;
	buf[1] = '\0';
	gtk_button_set_label(GTK_BUTTON(cell->button), buf);
}

static void reveal_bombs(AppState *state) {
	for (int r = 0; r < ROWS; r++) {
		for (int c = 0; c < COLS; c++) {
			Cell *cell = &state->cells[r][c];
			if (cell->content == 'B') {
				gtk_button_set_label(GTK_BUTTON(cell->button), "💣");
			} else if (!cell->revealed) {
				show_number(cell);
			}
			gtk_widget_set_sensitive(cell->button, FALSE);
		}
	}
}

static void reveal_zero_area(AppState *state, Cell *start) {
	int head = 0, tail = 0;
	queue[tail++] = start;

	while (head < tail) {
		Cell *cell = queue[head++];
		if (cell->revealed) {
			continue;
		}
		cell->revealed = TRUE;
		state->safe_remaining--;
		cell->mark = MARK_NONE;
		show_number(cell);
		if (cell->content != '0') {
			continue;
		}
		for (int i = 0; i < 8; i++) {
			int nr = cell->row + neighbor_dirs[i][0];
			int nc = cell->col + neighbor_dirs[i][1];
			if (!in_bounds(nr, nc)) {
				continue;
			}
			Cell *adj = &state->cells[nr][nc];
			if (!adj->revealed && adj->content != 'B') {
				if (tail < QUEUE_SIZE) {  // Add bounds check
					queue[tail++] = adj;
				}
			}
		}
	}
}

static void reveal_cell(Cell *cell) {
	AppState *state = cell->state;
	if (state->ended || cell->revealed) {
		return;
	}

	if (cell->mark == MARK_FLAG) {
		return; /* respect flags */
	}

	if (cell->content == 'B') {
#ifdef HANDLE_FIRST_CLICK
		if (state->is_first_click) {
			/* relocate the mine */
			cell->content = '0';
			for (int r = 0; r < ROWS; r++) {
				for (int c = 0; c < COLS; c++) {
					Cell *other = &state->cells[r][c];
					if (other->content != 'B' && other != cell) {
						other->content = 'B';
						compute_counts(state);
						reveal_cell(cell);
						return;
					}
				}
			}
		}
#endif
		gtk_button_set_label(GTK_BUTTON(cell->button), "💥");
		state->ended = TRUE;
		set_status(state, "💥 炸了");
		reveal_bombs(state);
#ifdef ENABLE_CELEBRATION
		celebrate(state, "💥");
#endif
		return;
	}

#ifdef HANDLE_FIRST_CLICK
	state->is_first_click = FALSE;
#endif

	reveal_zero_area(state, cell);

	if (state->safe_remaining <= 0) {
		state->ended = TRUE;
		set_status(state, "🎉 你赢了!");
		reveal_bombs(state);
#ifdef ENABLE_CELEBRATION
		celebrate(state, "🎉");
#endif
	}
}

static void cycle_mark(Cell *cell) {
	if (cell->revealed || cell->state->ended) {
		return;
	}

	switch (cell->mark) {
		case MARK_NONE:
#ifdef ENABLE_RANDOM_MODE
			if (cell->state->flagged >= cell->state->mines) {
#ifdef ENABLE_CELEBRATION
				celebrate(cell->state, "🚫");
#endif
				return;
			}
#endif
			cell->mark = MARK_FLAG;
			cell->state->flagged++;
			gtk_button_set_label(GTK_BUTTON(cell->button), "🚩");
			break;
		case MARK_FLAG:
			cell->mark = MARK_QUESTION;
			if (cell->state->flagged > 0) {
				cell->state->flagged--;
			}
			gtk_button_set_label(GTK_BUTTON(cell->button), "❓");
			break;
		case MARK_QUESTION:
			cell->mark = MARK_NONE;
			gtk_button_set_label(GTK_BUTTON(cell->button), "　");
			break;
	}

	update_flag_label(cell->state);
}

static void on_button_clicked(GtkButton *button, gpointer user_data) {
	(void)button;

	Cell *cell = user_data;
	reveal_cell(cell);
}

static void on_secondary_click(GtkGestureClick *gesture, gint n_press, double x, double y, gpointer user_data) {
	(void)gesture;
	(void)n_press;
	(void)x;
	(void)y;

	Cell *cell = user_data;
	cycle_mark(cell);
}

static void on_middle_click(GtkGestureClick *gesture, gint n_press, double x, double y, gpointer user_data) {
	(void)gesture;
	(void)n_press;
	(void)x;
	(void)y;

#ifdef ENABLE_DEBUG_MODE
	Cell *cell = user_data;
	g_print("cell: %c flag: %d revealed: %d, first: %d\n", cell->content, cell->mark, cell->revealed, cell->state->is_first_click);
#else
	(void)user_data;
#endif
}

#ifdef ENABLE_RANDOM_MODE
static void update_number(AppState *state) {
	for (int r = 0; r < ROWS; r++) {
		for (int c = 0; c < COLS; c++) {
			Cell *cell = &state->cells[r][c];
			if (cell->revealed) {
				show_number(cell);
			}
		}
	}
}

static void relocate_bomb(AppState *state) {
#ifdef ENABLE_DEBUG_MODE
	g_print("Timer tick\n");
#endif
	if (state->ended || state->is_first_click) {
		return;
	}
#ifdef ENABLE_DEBUG_MODE
	g_print("Relocating a bomb...\n");
#endif
	int random_index_from = g_random_int_range(0, MINE_COUNT);
	int random_index_to = g_random_int_range(0, ROWS * COLS);
	int count = 0;
	int done = 0;
	while (1) {
		for (int r = 0; r < ROWS; r++) {
			for (int c = 0; c < COLS; c++) {
				Cell *cell = &state->cells[r][c];
				if (!cell->revealed && cell->mark != MARK_FLAG) {
					if (done == 0 && cell->content == 'B') {
						if (count++ == random_index_from) {
							cell->content = '0';
#ifdef ENABLE_DEBUG_MODE
							g_print("Relocated bomb at (%d, %d)\n", r, c);
#endif
							done++;
							compute_counts(state);
							update_number(state);
							count = 0;
							continue;
						}
					}
					if (done == 1 && cell->content != 'B') {
						if (count++ == random_index_to) {
							cell->content = 'B';
#ifdef ENABLE_DEBUG_MODE
							g_print("New bomb at (%d, %d)\n", r, c);
#endif
							done++;
							compute_counts(state);
							update_number(state);
							return;
						}
					}
				}
			}
		}
		if (count == 0 && done == 0) {
			/* no bombs to relocate */
			return;
		}
	}
}

static gboolean on_timer_tick(gpointer user_data) {
	AppState *state = user_data;
	double fraction = gtk_progress_bar_get_fraction(GTK_PROGRESS_BAR(state->progress_bar)) + 0.01;
	if (state->ended || state->is_first_click) {
		fraction = 0.0;
	}
	if (fraction > 1.0) {
		fraction = 0.0;
		relocate_bomb(state);
	}
	gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(state->progress_bar), fraction);
	return G_SOURCE_CONTINUE;
}
#endif

static void on_restart_clicked(GtkButton *button, gpointer user_data) {
	(void)button;
	AppState *state = user_data;
	clear_board(state);
	sprinkle_mines(state);
	compute_counts(state);
}

static void build_board(AppState *state, GtkGrid *grid) {
	gtk_grid_set_row_spacing(grid, 4);
	gtk_grid_set_column_spacing(grid, 4);
	gtk_widget_set_halign(GTK_WIDGET(grid), GTK_ALIGN_CENTER);
	gtk_widget_set_valign(GTK_WIDGET(grid), GTK_ALIGN_CENTER);

	for (int r = 0; r < ROWS; r++) {
		for (int c = 0; c < COLS; c++) {
			Cell *cell = &state->cells[r][c];
			cell->content = '0';
			cell->revealed = FALSE;
			cell->mark = MARK_NONE;
			cell->state = state;
			cell->row = r;
			cell->col = c;

			GtkWidget *button = gtk_button_new_with_label("　");
			cell->button = button;
			gtk_widget_set_size_request(button, 50, 50);

			// https://discourse.gnome.org/t/gtkgestureclick-doesnt-send-release-signal-and-stops-after-a-click/12040
			g_signal_connect(button, "clicked", G_CALLBACK(on_button_clicked), cell);

			GtkGestureClick *secondary = GTK_GESTURE_CLICK(gtk_gesture_click_new());
			gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(secondary), GDK_BUTTON_SECONDARY);
			g_signal_connect(secondary, "released", G_CALLBACK(on_secondary_click), cell);
			gtk_widget_add_controller(button, GTK_EVENT_CONTROLLER(secondary));

			GtkGestureClick *middle = GTK_GESTURE_CLICK(gtk_gesture_click_new());
			gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(middle), GDK_BUTTON_MIDDLE);
			g_signal_connect(middle, "released", G_CALLBACK(on_middle_click), cell);
			gtk_widget_add_controller(button, GTK_EVENT_CONTROLLER(middle));

			gtk_grid_attach(grid, button, c, r, 1, 1);
		}
	}
}

static void on_window_destroy(GtkWidget *widget, gpointer data) {
	(void)widget;
	g_free(data);
}

static void activate(GtkApplication *app, gpointer user_data) {
	(void)user_data;

#ifdef USE_STYLESHEET
	GtkCssProvider *css_provider = gtk_css_provider_new();
	gtk_css_provider_load_from_string(css_provider,
		".header label { font-size: 18px; font-weight: bold; } "
		"grid button { font-size: 24px; padding: 0px; } "
		".transparent-window { background-color: transparent; } "
		".spinning-label { font-size: 500px; animation: spin 2s linear; margin: 100px; } "
		"@keyframes spin { 0% { transform: scale(0) rotate(0deg); } 50% { transform: scale(1) rotate(360deg); } 100% { transform: scale(0) rotate(720deg); } }");

	GdkDisplay *display = gdk_display_get_default();
	gtk_style_context_add_provider_for_display(display,
		GTK_STYLE_PROVIDER(css_provider),
		GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
	g_object_unref(css_provider);
#endif

	AppState *state = g_new0(AppState, 1);
	state->window = gtk_application_window_new(app);
	gtk_window_set_title(GTK_WINDOW(state->window), "扫雷");
	gtk_window_set_default_size(GTK_WINDOW(state->window), 480, 520);
	gtk_window_set_resizable(GTK_WINDOW(state->window), FALSE);

	state->root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_set_margin_top(state->root, 16);
	gtk_widget_set_margin_bottom(state->root, 16);
	gtk_widget_set_margin_start(state->root, 16);
	gtk_widget_set_margin_end(state->root, 16);
	gtk_window_set_child(GTK_WINDOW(state->window), state->root);

	GtkWidget *header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_widget_add_css_class(header, "header");
	gtk_box_append(GTK_BOX(state->root), header);

	state->mine_label = gtk_label_new("");
	gtk_widget_set_halign(state->mine_label, GTK_ALIGN_START);
	gtk_box_append(GTK_BOX(header), state->mine_label);

	state->flag_label = gtk_label_new("");
	gtk_widget_set_halign(state->flag_label, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(header), state->flag_label);

	state->status_label = gtk_label_new("🙂 游戏中");
	gtk_widget_set_halign(state->status_label, GTK_ALIGN_END);
	gtk_box_append(GTK_BOX(header), state->status_label);

	GtkWidget *restart = gtk_button_new_with_label("↻ 重开");
	gtk_box_append(GTK_BOX(header), restart);

#ifdef ENABLE_RANDOM_MODE
	state->progress_bar = gtk_progress_bar_new();
	gtk_widget_set_halign(state->progress_bar, GTK_ALIGN_FILL);
	gtk_widget_set_valign(state->progress_bar, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(header), state->progress_bar);
#endif

	GtkWidget *grid = gtk_grid_new();
	gtk_box_append(GTK_BOX(state->root), grid);
	state->grid = grid;

	build_board(state, GTK_GRID(grid));
	clear_board(state);
	sprinkle_mines(state);
	compute_counts(state);

#ifdef ENABLE_RANDOM_MODE
	g_timeout_add(TIMER_INTERVAL_MS / 100, on_timer_tick, state);
#endif

	g_signal_connect(restart, "clicked", G_CALLBACK(on_restart_clicked), state);

	g_signal_connect(state->window, "destroy", G_CALLBACK(on_window_destroy), state);
	gtk_window_present(GTK_WINDOW(state->window));
}

int main(int argc, char **argv) {
	GtkApplication *app = gtk_application_new("top.khyan.minesweeper.gtk", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);

	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);

	return status;
}
