#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib/tui_lib.h"

// ===== SIMPLE ACTION FUNCTIONS =====

void action_say_hello() {
    char* name = ShowFormField("Enter your name");
    if (name && strlen(name) > 0) {
        char message[256];
        snprintf(message, sizeof(message), "Hello, %s! Nice to meet you.", name);
        ShowSuccess(message);
    } else {
        ShowError("No name entered!");
    }
    free(name);
}

void action_show_info() {
    char* info[] = {
        "This is a generic TUI library example.",
        "It demonstrates menus, dialogs, and text input.",
        "All boxes dynamically resize based on content.",
        "Long text wraps automatically when too long."
    };
    ShowInfo("About This Example", info, 4);
}

void action_show_data() {
    char* labels[] = {"Title", "Author", "Year", "Version"};
    char* values[] = {"TUI Library Example", "Developer", "2026", "1.0"};
    ShowDataBox("Project Information", labels, values, 4);
}

void action_adjust_box_width() {
    clrscr();
    printf("\n");
    printf("╔══════════════════════════════════╗\n");
    printf("║  Box Width Configuration         ║\n");
    printf("╠══════════════════════════════════╣\n");
    printf("║  Current Settings:               ║\n");
    printf("║  Min Width: 32                   ║\n");
    printf("║  Max Width: 60                   ║\n");
    printf("║                                  ║\n");
    printf("║  Changing to: Min=40, Max=80    ║\n");
    printf("╚══════════════════════════════════╝\n\n");
    
    SetBoxWidthLimits(40, 80);
    
    printf("Press Enter to see menus with new width...");
    fflush(stdout);
    int ch;
    do { ch = _getch(); } while (ch != 10);
    
    ShowSuccess("Box widths updated to Min=40, Max=80");
    
    SetBoxWidthLimits(32, 60);  // Reset
}

void action_dynamic_content() {
    char* long_text = "This is a very long text that will automatically wrap across multiple lines when it exceeds the maximum box width, demonstrating the dynamic text wrapping feature of the TUI library.";
    ShowMessage("Long Text Example", long_text);
}

void action_list_demo() {
    clrscr();
    printf("\n");
    
    char* items[] = {
        "1. First item",
        "2. Second item with a longer description that might wrap",
        "3. Third item",
        "4. Item with special chars: @#$%&*()",
        "5. Back"
    };
    
    PrintMenuBox("List Demo", items, 5);
    
    char* choice_str = InputPrompt();
    int choice = atoi(choice_str);
    free(choice_str);
    
    if (choice >= 1 && choice <= 4) {
        char message[256];
        snprintf(message, sizeof(message), "You selected: %s", items[choice - 1]);
        ShowInfo("Selection", (char*[]){message}, 1);
    }
}

void action_show_chart() {
    // Sample data: monthly sales figures
    double sales_data[] = {10.5, 25.3, 15.8, 40.2, 35.7, 50.1, 30.4, 45.9};
    int data_count = 8;
    
    ShowLineChart("Monthly Sales Data", sales_data, data_count, "Units Sold");
}

void action_exit() {
    clrscr();
    printf("\nGoodbye!\n\n");
    exit(0);
}

// ===== SUBMENU: DIALOGS =====

static MenuLayout dialog_submenu_layout;
static MenuItem dialog_items[4];

void show_dialog_submenu() {
    RenderMenu(&dialog_submenu_layout);
}

// ===== SUBMENU: CONFIGURATION =====

static MenuLayout config_submenu_layout;
static MenuItem config_items[4];

void show_config_submenu() {
    RenderMenu(&config_submenu_layout);
}

// ===== MAIN MENU =====

static MenuLayout main_menu_layout;
static MenuItem main_items[4];

void show_main_menu() {
    RenderMenu(&main_menu_layout);
}

// ===== INITIALIZATION =====

void setup_menus() {
    // Dialog submenu
    dialog_items[0] = (MenuItem){"Say Hello", 0, {.action = action_say_hello}};
    dialog_items[1] = (MenuItem){"Show Info", 0, {.action = action_show_info}};
    dialog_items[2] = (MenuItem){"Show Data Box", 0, {.action = action_show_data}};
    dialog_items[3] = (MenuItem){"Back", 0, {.action = NULL}};
    dialog_submenu_layout = (MenuLayout){"Dialog Examples", dialog_items, 4};
    
    // Config submenu
    config_items[0] = (MenuItem){"Adjust Box Width", 0, {.action = action_adjust_box_width}};
    config_items[1] = (MenuItem){"Dynamic Content Example", 0, {.action = action_dynamic_content}};
    config_items[2] = (MenuItem){"Show Line Chart", 0, {.action = action_show_chart}};
    config_items[3] = (MenuItem){"Back", 0, {.action = NULL}};
    config_submenu_layout = (MenuLayout){"Configuration", config_items, 4};
    
    // Main menu
    main_items[0] = (MenuItem){"Dialog Examples", 1, {.submenu = &dialog_submenu_layout}};
    main_items[1] = (MenuItem){"Configuration", 1, {.submenu = &config_submenu_layout}};
    main_items[2] = (MenuItem){"List Demo", 0, {.action = action_list_demo}};
    main_items[3] = (MenuItem){"Exit", 0, {.action = action_exit}};
    main_menu_layout = (MenuLayout){"TUI Library Examples", main_items, 4};
}

int main() {
    // Initialize terminal for raw input
    init_terminal();
    
    // Setup all menus
    setup_menus();
    
    // Enter main menu loop
    show_main_menu();
    
    // Cleanup (should not reach here due to exit action)
    restore_terminal();
    return 0;
}
