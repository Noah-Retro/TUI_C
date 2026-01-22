typedef struct {
    int X;
    int Y;
} COORD;

// Forward declarations for recursive menu structure
typedef struct MenuLayout MenuLayout;
typedef struct MenuItem MenuItem;

// Menu item can be either a submenu or a function
typedef struct MenuItem {
    char name[500];
    int is_submenu;  // 1 = submenu (MenuLayout*), 0 = function (void*)
    union {
        MenuLayout* submenu;
        void (*action)();
    } target;
} MenuItem;

// Menu structure for rendering
typedef struct MenuLayout {
    char title[500];
    MenuItem* options;
    int num_options;
    void (*on_update)(struct MenuLayout* menu); // optional dynamic update hook
} MenuLayout;

// Layout panel for multi-menu display
typedef struct {
    int x;           // Column position (0-based)
    int y;           // Row position (0-based)
    int width;       // Width in columns (0 = auto)
    int height;      // Height in rows (0 = auto)
    int padding;     // Padding around panel
    int selected;    // Currently selected menu item (0-based)
    MenuLayout* menu;
    MenuLayout** menu_stack;    // Stack of menus for back navigation
    int menu_depth;             // Current depth in menu stack
    int menu_capacity;          // Capacity of menu_stack
} LayoutPanel;

// Screen layout with multiple panels
typedef struct {
    LayoutPanel* panels;
    int num_panels;
    int active_panel;  // Currently focused panel
} ScreenLayout;

// Form field structure
typedef struct {
    char label[500];
    char value[500];
} FormField;

// Generic terminal I/O functions
extern int _getch();
extern void init_terminal();
extern void restore_terminal();
extern void clrscr();
extern char* InputPrompt();
extern void SetBoxWidthLimits(int min_width, int max_width);

// Generic menu rendering function
extern int RenderMenu(MenuLayout* menu);

// Multi-panel layout rendering
extern ScreenLayout* CreateScreenLayout(int num_panels);
extern void AddPanelToLayout(ScreenLayout* layout, int index, int x, int y, int width, int height, int padding, MenuLayout* menu);
extern void AutoLayoutHorizontal(ScreenLayout* layout, int start_x, int start_y, int padding);
extern void AutoLayoutVertical(ScreenLayout* layout, int start_x, int start_y, int padding);
extern void AutoLayoutGrid(ScreenLayout* layout, int cols, int start_x, int start_y, int padding);
extern int RenderScreenLayout(ScreenLayout* layout);
extern void FreeScreenLayout(ScreenLayout* layout);

// Generic dialog/message functions
extern void ShowMessage(char* title, char* message);
extern void ShowSuccess(char* message);
extern void ShowError(char* message);
extern void WarningPrompt(char* message, int box_width);
extern char* ShowFormField(char* label);
extern void ShowInfo(char* title, char** info_lines, int num_lines);
extern void ShowDataBox(char* title, char** labels, char** values, int num_fields);
extern void PrintMenuBox(char* title, char** options, int count);
extern void WaitUntilEnterPressed();
extern void ShowLineChart(const char* title, double* values, int count, const char* y_label);
// System monitor (Linux): live CPU, memory, disk, load, temperature
extern void ShowSystemMonitor();
// Submenu version for multi-panel integration
extern struct MenuLayout* CreateSystemMonitorMenu();
extern void UpdateSystemMonitorMenu(struct MenuLayout* menu);
extern void FreeSystemMonitorMenu(struct MenuLayout* menu);

