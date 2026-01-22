#include <stdio.h>
#include <stdlib.h>
#include "lib/tui_lib.h"

// ===== SIMPLE DEMO ACTIONS =====

void action_hello() {
    ShowMessage("Greeting", "Hello from Panel!");
}

void action_info() {
    char* lines[] = {"This is an info message", "With multiple lines"};
    ShowInfo("Information", lines, 2);
}

void action_success() {
    ShowSuccess("Operation successful!");
}

void action_error() {
    ShowError("This is an error");
}

void action_data() {
    char* labels[] = {"Name", "Value", "Status"};
    char* values[] = {"Data1", "123", "Active"};
    ShowDataBox("Data Display", labels, values, 3);
}

void action_chart() {
    double data[] = {10.5, 25.3, 15.8, 40.2, 35.7, 50.1, 30.4, 45.9};
    int count = 8;
    ShowLineChart("Performance Chart", data, count, "Score");
}

// ===== MENU DEFINITIONS =====

// Panel 1: Quick Actions
static MenuLayout panel1_menu;
static MenuItem panel1_items[4];

// Panel 2: Dialogs
static MenuLayout panel2_menu;
static MenuItem panel2_items[5];

// Panel 3: Advanced
static MenuLayout panel3_menu;
static MenuItem panel3_items[4];
static MenuLayout* panel3_sys_menu;

// Panel 4: With Submenus
static MenuLayout panel4_menu;
static MenuLayout panel4_sub1_menu;
static MenuLayout panel4_sub2_menu;
static MenuItem panel4_items[4];
static MenuItem panel4_sub1_items[3];
static MenuItem panel4_sub2_items[3];

void init_menus() {
    // Panel 1: Quick Actions
    panel1_items[0] = (MenuItem){"Say Hello", 0, {.action = action_hello}};
    panel1_items[1] = (MenuItem){"Show Info", 0, {.action = action_info}};
    panel1_items[2] = (MenuItem){"Show Success", 0, {.action = action_success}};
    panel1_items[3] = (MenuItem){"Exit", 0, {.action = NULL}};
    panel1_menu = (MenuLayout){"Quick Actions", panel1_items, 4};
    
    // Panel 2: Dialogs
    panel2_items[0] = (MenuItem){"Success", 0, {.action = action_success}};
    panel2_items[1] = (MenuItem){"Error", 0, {.action = action_error}};
    panel2_items[2] = (MenuItem){"Data Box", 0, {.action = action_data}};
    panel2_items[3] = (MenuItem){"Info", 0, {.action = action_info}};
    panel2_items[4] = (MenuItem){"Exit", 0, {.action = NULL}};
    panel2_menu = (MenuLayout){"Dialog Examples", panel2_items, 5};
    
    // Panel 3: Advanced
    panel3_items[0] = (MenuItem){"Line Chart", 0, {.action = action_chart}};
    panel3_sys_menu = CreateSystemMonitorMenu();
    panel3_items[1] = (MenuItem){"System Monitor (Submenu)", 1, {.submenu = panel3_sys_menu}};
    panel3_items[2] = (MenuItem){"Data Display", 0, {.action = action_data}};
    panel3_items[3] = (MenuItem){"Exit", 0, {.action = NULL}};
    panel3_menu = (MenuLayout){"Visualization", panel3_items, 4};
    
    // Panel 4: Submenus
    // Panel 4 Submenu 1
    panel4_sub1_items[0] = (MenuItem){"Sub 1.1", 0, {.action = action_success}};
    panel4_sub1_items[1] = (MenuItem){"Sub 1.2", 0, {.action = action_info}};
    panel4_sub1_items[2] = (MenuItem){"Back", 0, {.action = NULL}};
    panel4_sub1_menu = (MenuLayout){"Submenu 1", panel4_sub1_items, 3};
    
    // Panel 4 Submenu 2
    panel4_sub2_items[0] = (MenuItem){"Sub 2.1", 0, {.action = action_hello}};
    panel4_sub2_items[1] = (MenuItem){"Sub 2.2", 0, {.action = action_data}};
    panel4_sub2_items[2] = (MenuItem){"Back", 0, {.action = NULL}};
    panel4_sub2_menu = (MenuLayout){"Submenu 2", panel4_sub2_items, 3};
    
    // Panel 4 Main Menu
    panel4_items[0] = (MenuItem){"Submenu 1", 1, {.submenu = &panel4_sub1_menu}};
    panel4_items[1] = (MenuItem){"Submenu 2", 1, {.submenu = &panel4_sub2_menu}};
    panel4_items[2] = (MenuItem){"Direct Action", 0, {.action = action_chart}};
    panel4_items[3] = (MenuItem){"Exit", 0, {.action = NULL}};
    panel4_menu = (MenuLayout){"Menu with Subs", panel4_items, 4};
}

// ===== LAYOUT DEMOS =====

void demo_horizontal_layout() {
    ScreenLayout* layout = CreateScreenLayout(4);
    
    // Assign menus to panels
    layout->panels[0].menu = &panel1_menu;
    layout->panels[1].menu = &panel2_menu;
    layout->panels[2].menu = &panel3_menu;
    layout->panels[3].menu = &panel4_menu;
    
    // Auto-arrange horizontally with 2 spaces padding
    AutoLayoutHorizontal(layout, 2, 2, 2);
    
    // Render
    RenderScreenLayout(layout);
    
    // Cleanup
    FreeScreenLayout(layout);
    if (panel3_sys_menu) { FreeSystemMonitorMenu(panel3_sys_menu); panel3_sys_menu = NULL; }
}

void demo_grid_layout() {
    ScreenLayout* layout = CreateScreenLayout(4);
    
    // Assign menus to panels
    layout->panels[0].menu = &panel1_menu;
    layout->panels[1].menu = &panel2_menu;
    layout->panels[2].menu = &panel3_menu;
    layout->panels[3].menu = &panel4_menu;
    
    // Auto-arrange in 2-column grid with 2 spaces padding
    AutoLayoutGrid(layout, 3, 2, 2, 2);
    
    // Render
    RenderScreenLayout(layout);
    
    // Cleanup
    FreeScreenLayout(layout);
    if (panel3_sys_menu) { FreeSystemMonitorMenu(panel3_sys_menu); panel3_sys_menu = NULL; }
}

void demo_manual_layout() {
    ScreenLayout* layout = CreateScreenLayout(4);
    
    // Manually position panels 
    AddPanelToLayout(layout, 0, 2, 2, 0, 0, 2, &panel1_menu);     // Top-left
    AddPanelToLayout(layout, 1, 45, 2, 0, 0, 2, &panel2_menu);    // Top-right
    AddPanelToLayout(layout, 2, 2, 15, 0, 0, 2, &panel3_menu);    // Bottom-left
    AddPanelToLayout(layout, 3, 45, 15, 0, 0, 2, &panel4_menu);   // Bottom-right
    
    // Render
    RenderScreenLayout(layout);
    
    // Cleanup
    FreeScreenLayout(layout);
    if (panel3_sys_menu) { FreeSystemMonitorMenu(panel3_sys_menu); panel3_sys_menu = NULL; }
}

// ===== MAIN MENU =====

static MenuLayout main_menu;
static MenuItem main_items[4];

void show_main_menu() {
    main_items[0] = (MenuItem){"Horizontal Layout (Auto)", 0, {.action = demo_horizontal_layout}};
    main_items[1] = (MenuItem){"Grid Layout (Auto)", 0, {.action = demo_grid_layout}};
    main_items[2] = (MenuItem){"Manual Layout", 0, {.action = demo_manual_layout}};
    main_items[3] = (MenuItem){"Exit", 0, {.action = NULL}};
    main_menu = (MenuLayout){"Multi-Panel Layout Demos", main_items, 4};
    
    RenderMenu(&main_menu);
}

int main() {
    // Initialize terminal
    init_terminal();
    
    // Initialize menus
    init_menus();
    
    // Show main menu
    show_main_menu();
    
    // Restore terminal
    restore_terminal();
    
    return 0;
}
