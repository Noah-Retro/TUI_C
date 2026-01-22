#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "lib/student.h"
#include "lib/classes.h"
#include "lib/db.h"
#include "lib/tui_lib.h"

#define MAX_STUDENTS 500
#define MAX_CLASSES 500

// Global database handle
sqlite3 *db;

// Forward declarations for menu functions
void menu_about();
void menu_exit();

// Forward declarations for TUI operations
void tui_add_student();
void tui_list_all_students();
void tui_student_submenu(int student_id);
void tui_add_class();
void tui_list_all_classes();
void tui_class_submenu(int class_id);

// Small helpers to reduce repetitive prompt/parse patterns
static void prompt_string_field(const char* label, char* out, size_t out_size) {
    char* input = ShowFormField((char*)label);
    if (!input) {
        out[0] = '\0';
        return;
    }
    snprintf(out, out_size, "%s", input);
    free(input);
}

static int prompt_int_field(const char* label) {
    char* input = ShowFormField((char*)label);
    int value = input ? atoi(input) : 0;
    free(input);
    return value;
}

static double prompt_double_field(const char* label) {
    char* input = ShowFormField((char*)label);
    double value = input ? atof(input) : 0.0;
    free(input);
    return value;
}

static int menu_choice(const char* title, char** options, int count) {
    PrintMenuBox((char*)title, options, count);
    char* choice_str = InputPrompt();
    int choice = choice_str ? atoi(choice_str) : 0;
    free(choice_str);
    return choice;
}

static int confirm_action(const char* title) {
    char* options[] = {"1. Confirm", "2. Cancel"};
    return menu_choice(title, options, 2) == 1;
}

typedef struct {
    const char* title;
    const char* empty_message;
    int max_items;
    int item_size;
    int (*fetch)(sqlite3*, void*, int);
    void (*format_row)(const void*, char*, size_t);
    void (*on_select)(const void*);
} ListConfig;

static void list_view(ListConfig cfg) {
    void* items = malloc(cfg.item_size * cfg.max_items);
    if (!items) return;

    while (1) {
        int count = cfg.fetch(db, items, cfg.max_items);
        if (count == 0) {
            char* msg[] = {(char*)cfg.empty_message};
            ShowInfo((char*)cfg.title, msg, 1);
            break;
        }

        int total = count + 1; // + Back
        MenuItem* menu_items = malloc(total * sizeof(MenuItem));
        for (int i = 0; i < count; i++) {
            char buf[120];
            cfg.format_row((char*)items + (i * cfg.item_size), buf, sizeof(buf));
            snprintf(menu_items[i].name, sizeof(menu_items[i].name), "%s", buf);
            menu_items[i].is_submenu = 0;
            menu_items[i].target.action = NULL;
        }
        snprintf(menu_items[count].name, sizeof(menu_items[count].name), "Back");
        menu_items[count].is_submenu = 0;
        menu_items[count].target.action = NULL;

        MenuLayout layout;
        memset(&layout, 0, sizeof(layout));
        snprintf(layout.title, sizeof(layout.title), "%s", cfg.title);
        layout.options = menu_items;
        layout.num_options = total;
        int choice = RenderMenu(&layout);
        free(menu_items);

        if (choice == 0 || choice == total) break;
        if (choice < 1 || choice > count) continue;
        cfg.on_select((char*)items + ((choice - 1) * cfg.item_size));
    }

    free(items);
}

static void format_student_row(const void* item, char* out, size_t out_size) {
    const StudentListItem* s = (const StudentListItem*)item;
    snprintf(out, out_size, "%-20s Age:%d (ID:%d)", s->name, s->age, s->id);
}

static void format_class_row(const void* item, char* out, size_t out_size) {
    const ClassListItem* c = (const ClassListItem*)item;
    snprintf(out, out_size, "%-16s Cr:%d Gr:%.1f (ID:%d)", c->class_name, c->credits, c->grade, c->id);
}

static void select_student_row(const void* item) {
    const StudentListItem* s = (const StudentListItem*)item;
    tui_student_submenu(s->id);
}

static void select_class_row(const void* item) {
    const ClassListItem* c = (const ClassListItem*)item;
    tui_class_submenu(c->id);
}

// ===== STUDENT OPERATIONS =====

void tui_add_student() {
    char name[100];
    prompt_string_field("Student Name", name, sizeof(name));
    if (strlen(name) == 0) {
        ShowError("No name entered!");
        return;
    }
    int age = prompt_int_field("Student Age");
    
    int result = insert_student(db, name, age);
    if (result == SQLITE_OK || result == 101) {  // 101 = SQLITE_DONE
        StudentListItem all_students[MAX_STUDENTS];
        int total = get_all_students(db, all_students, MAX_STUDENTS);
        if (total > 0) {
            StudentListItem inserted = all_students[total - 1];
            char id_str[50], age_display[50];
            snprintf(id_str, sizeof(id_str), "%d", inserted.id);
            snprintf(age_display, sizeof(age_display), "%d", inserted.age);
            
            char* labels[] = {"ID", "Name", "Age"};
            char* values[] = {id_str, name, age_display};
            ShowDataBox("Student Added", labels, values, 3);
        }
    } else {
        ShowError("Failed to add student!");
    }
}

void tui_list_all_students() {
    ListConfig cfg = {
        .title = "All Students",
        .empty_message = "No students found",
        .max_items = MAX_STUDENTS,
        .item_size = sizeof(StudentListItem),
        .fetch = (int (*)(sqlite3*, void*, int))get_all_students,
        .format_row = format_student_row,
        .on_select = select_student_row
    };
    list_view(cfg);
}

// Helpers to keep tui_student_submenu compact
static void student_show_details(const struct Student* student) {
    char id_str[50], age_str[50];
    char name_buf[100];
    snprintf(id_str, sizeof(id_str), "%d", student->id);
    snprintf(age_str, sizeof(age_str), "%d", student->age);
    snprintf(name_buf, sizeof(name_buf), "%s", student->name);
    char* labels[] = {"ID", "Name", "Age"};
    char* values[] = {id_str, name_buf, age_str};
    ShowDataBox("Student Information", labels, values, 3);
    WaitUntilEnterPressed();
}

static void student_show_classes(int student_id) {
    ClassListItem classes[MAX_CLASSES];
    int count = get_student_classes(db, student_id, classes, MAX_CLASSES);
    if (count == 0) {
        char* msg[] = {"No classes enrolled"};
        ShowInfo("Student Classes", msg, 1);
        return;
    }
    char** info = malloc(count * sizeof(char*));
    for (int i = 0; i < count; i++) {
        info[i] = malloc(100);
        snprintf(info[i], 100, "%d. %-16s Cr:%d Gr:%.1f", i + 1, classes[i].class_name, classes[i].credits, classes[i].grade);
    }
    ShowInfo("Student Classes", info, count);
    for (int i = 0; i < count; i++) free(info[i]);
    free(info);
}

static void student_enroll(int student_id) {
    ClassListItem available[MAX_CLASSES];
    int count = get_available_classes_for_student(db, student_id, available, MAX_CLASSES);
    if (count == 0) {
        WarningPrompt("Already enrolled in all classes", 32);
        return;
    }
    char** options = malloc((count + 1) * sizeof(char*));
    for (int i = 0; i < count; i++) {
        options[i] = malloc(100);
        snprintf(options[i], 100, "%d. %-18s Cr:%d", i + 1, available[i].class_name, available[i].credits);
    }
    options[count] = malloc(100);
    snprintf(options[count], 100, "%d. Cancel", count + 1);
    int choice = menu_choice("Available Classes", options, count + 1);
    for (int i = 0; i <= count; i++) free(options[i]);
    free(options);
    if (choice < 1 || choice > count + 1 || choice == count + 1) return;
    int rc = insert_student_class(db, student_id, available[choice - 1].id);
    WarningPrompt(rc == 0 || rc == 101 ? "Enrolled successfully!" : "Failed to enroll!", 23);
}

static void student_update(int student_id) {
    char new_name[100];
    prompt_string_field("New Name", new_name, sizeof(new_name));
    int new_age = prompt_int_field("New Age");
    int rc = update_student(db, student_id, new_name, new_age);
    WarningPrompt(rc == 0 || rc == 101 ? "Student updated!" : "Failed to update!", 18);
}

static int student_delete(int student_id) {
    if (!confirm_action("Delete Student?")) return 0;
    int rc = delete_student(db, student_id);
    WarningPrompt(rc == 0 || rc == 101 ? "Student deleted!" : "Failed to delete!", 18);
    return rc == 0 || rc == 101;
}
static int current_student_id = -1;
static int student_deleted_flag = 0;

static void action_student_details() {
    struct Student s;
    if (get_student_by_id(db, current_student_id, &s) != 100) {
        WarningPrompt("Student not found!", 20);
        return;
    }
    student_show_details(&s);
}

static void action_student_classes() { student_show_classes(current_student_id); }
static void action_student_enroll() { student_enroll(current_student_id); }
static void action_student_update() { student_update(current_student_id); }
static void action_student_delete() {
    if (student_delete(current_student_id)) student_deleted_flag = 1;
}

void tui_student_submenu(int student_id) {
    current_student_id = student_id;
    student_deleted_flag = 0;

    while (1) {
        struct Student s;
        if (get_student_by_id(db, current_student_id, &s) != 100) {
            WarningPrompt("Student not found!", 20);
            return;
        }

        MenuItem items[6] = {
            {"View Details", 0, {.action = action_student_details}},
            {"View Enrolled Classes", 0, {.action = action_student_classes}},
            {"Enroll in Class", 0, {.action = action_student_enroll}},
            {"Update Info", 0, {.action = action_student_update}},
            {"Delete Student", 0, {.action = action_student_delete}},
            {"Back", 0, {.action = NULL}}
        };
        MenuLayout layout = {"Student", items, 6};

        int choice = RenderMenu(&layout);
        if (student_deleted_flag || choice == 6 || choice == 0) return;
    }
}

// ===== CLASS SUBMENU ACTIONS =====

static int current_class_id = -1;
static int class_deleted_flag = 0;

static void action_class_details() {
    struct classes c;
    if (get_class_by_id(db, current_class_id, &c) != 100) {
        WarningPrompt("Class not found!", 18);
        return;
    }
    char id_str[50], credits_str[50], grade_str[50];
    snprintf(id_str, sizeof(id_str), "%d", c.id);
    snprintf(credits_str, sizeof(credits_str), "%d", c.credits);
    snprintf(grade_str, sizeof(grade_str), "%.2f", c.grade);
    char* labels[] = {"ID", "Name", "Credits", "Grade"};
    char* values[] = {id_str, c.class_name, credits_str, grade_str};
    ShowDataBox("Class Information", labels, values, 4);
    WaitUntilEnterPressed();
}

static void action_class_students() {
    StudentListItem students[MAX_STUDENTS];
    int student_count = get_students_in_class(db, current_class_id, students, MAX_STUDENTS);
    if (student_count == 0) {
        char* no_students[] = {"No students enrolled"};
        ShowInfo("Class Students", no_students, 1);
        return;
    }
    char** student_info = malloc(student_count * sizeof(char*));
    for (int i = 0; i < student_count; i++) {
        student_info[i] = malloc(100);
        snprintf(student_info[i], 100, "%d. %-20s Age:%d", i + 1, students[i].name, students[i].age);
    }
    ShowInfo("Class Students", student_info, student_count);
    for (int i = 0; i < student_count; i++) free(student_info[i]);
    free(student_info);
}

static void action_class_update() {
    char new_name[100];
    prompt_string_field("New Name", new_name, sizeof(new_name));
    int new_credits = prompt_int_field("New Credits");
    double new_grade = prompt_double_field("New Grade");
    int rc = update_class(db, current_class_id, new_name, new_credits, new_grade);
    WarningPrompt(rc == 0 || rc == 101 ? "Class updated!" : "Failed to update!", 18);
}

static void action_class_delete() {
    if (!confirm_action("Delete Class?")) return;
    int del_result = delete_class(db, current_class_id);
    if (del_result == 0 || del_result == 101) {
        WarningPrompt("Class deleted!", 16);
        class_deleted_flag = 1;
    } else {
        WarningPrompt("Failed to delete!", 18);
    }
}

// ===== CLASS OPERATIONS =====

void tui_add_class() {
    char class_name[100];
    prompt_string_field("Class Name", class_name, sizeof(class_name));
    if (strlen(class_name) == 0) {
        ShowError("No class name entered!");
        return;
    }
    int credits = prompt_int_field("Credits");
    double grade = prompt_double_field("Grade");
    
    int result = insert_class(db, class_name, credits, grade);
    if (result == 0 || result == 101) {
        ClassListItem all_classes[MAX_CLASSES];
        int total = get_all_classes(db, all_classes, MAX_CLASSES);
        if (total > 0) {
            ClassListItem inserted = all_classes[total - 1];
            
            char id_str[50], credits_display[50], grade_display[50];
            snprintf(id_str, sizeof(id_str), "%d", inserted.id);
            snprintf(credits_display, sizeof(credits_display), "%d", inserted.credits);
            snprintf(grade_display, sizeof(grade_display), "%.2f", inserted.grade);
            
            char* labels[] = {"ID", "Name", "Credits", "Grade"};
            char* values[] = {id_str, class_name, credits_display, grade_display};
            ShowDataBox("Class Added", labels, values, 4);
        }
    } else {
        ShowError("Failed to add class!");
    }
}

void tui_list_all_classes() {
    ListConfig cfg = {
        .title = "All Classes",
        .empty_message = "No classes found",
        .max_items = MAX_CLASSES,
        .item_size = sizeof(ClassListItem),
        .fetch = (int (*)(sqlite3*, void*, int))get_all_classes,
        .format_row = format_class_row,
        .on_select = select_class_row
    };
    list_view(cfg);
}

void tui_class_submenu(int class_id) {
    current_class_id = class_id;
    class_deleted_flag = 0;

    MenuItem items[5] = {
        {"View Details", 0, {.action = action_class_details}},
        {"View Enrolled Students", 0, {.action = action_class_students}},
        {"Update Info", 0, {.action = action_class_update}},
        {"Delete Class", 0, {.action = action_class_delete}},
        {"Back", 0, {.action = NULL}}
    };
    MenuLayout layout = {"Class", items, 5};

    while (1) {
        int choice = RenderMenu(&layout);
        if (class_deleted_flag || choice == 5 || choice == 0) return;
    }
}

// Forward declarations for hierarchical menus
static MenuLayout student_menu_layout;
static MenuLayout class_menu_layout;
static MenuLayout main_menu_layout;

static MenuItem student_menu_items[3];
static MenuItem class_menu_items[3];
static MenuItem main_menu_items[4];

static void build_menus() {
    student_menu_items[0] = (MenuItem){"List All Students", 0, {.action = tui_list_all_students}};
    student_menu_items[1] = (MenuItem){"Add Student", 0, {.action = tui_add_student}};
    student_menu_items[2] = (MenuItem){"Back", 0, {.action = NULL}};
    student_menu_layout = (MenuLayout){"Student Management", student_menu_items, 3};

    class_menu_items[0] = (MenuItem){"List All Classes", 0, {.action = tui_list_all_classes}};
    class_menu_items[1] = (MenuItem){"Add Class", 0, {.action = tui_add_class}};
    class_menu_items[2] = (MenuItem){"Back", 0, {.action = NULL}};
    class_menu_layout = (MenuLayout){"Class Management", class_menu_items, 3};

    main_menu_items[0] = (MenuItem){"Manage Students", 1, {.submenu = &student_menu_layout}};
    main_menu_items[1] = (MenuItem){"Manage Classes", 1, {.submenu = &class_menu_layout}};
    main_menu_items[2] = (MenuItem){"About", 0, {.action = menu_about}};
    main_menu_items[3] = (MenuItem){"Exit", 0, {.action = menu_exit}};
    main_menu_layout = (MenuLayout){"Student Management System", main_menu_items, 4};
}

void menu_about() {
    char* about_info[] = {
        "List all students/classes",
        "Click to select & manage",
        "Enroll from student menu",
        "Update/Delete options"
    };
    ShowInfo("Student Management System", about_info, 4);
}

void menu_exit() {
    sqlite3_close(db);
    restore_terminal();
    exit(0);
}

int main() {
    init_terminal();
    SetBoxWidthLimits(50, 80);

    int rc = sqlite3_open(db_name, &db);
    if (rc) {
        ShowError("Can't open database!");
        restore_terminal();
        return 1;
    }
    
    // Initialize database schema in db.c
    if (initialize_database(db) != 0) {
        ShowError("Failed to initialize database!");
        sqlite3_close(db);
        restore_terminal();
        return 1;
    }

    build_menus();

    RenderMenu(&main_menu_layout);
    
    sqlite3_close(db);
    restore_terminal();
    
    return 0;
}
