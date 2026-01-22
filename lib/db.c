#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sqlite3.h>
#include "db.h"
#include "student.h"
#include "classes.h"

const char *db_name = "student_management.db";
const char *student_table = "students";
const char *classes_table = "classes";
const char *create_student_table_sql = "CREATE TABLE IF NOT EXISTS students (id INTEGER PRIMARY KEY, name TEXT, age INTEGER);";
const char *create_classes_table_sql = "CREATE TABLE IF NOT EXISTS classes (id INTEGER PRIMARY KEY, class_name TEXT, credits INTEGER, grade REAL);";   
const char *create_studen_classes_table_sql = "CREATE TABLE IF NOT EXISTS student_classes (student_id INTEGER, class_id INTEGER, FOREIGN KEY(student_id) REFERENCES students(id), FOREIGN KEY(class_id) REFERENCES classes(id));";
const char *insert_student_sql = "INSERT INTO students (name, age) VALUES (?, ?);";
const char *insert_class_sql = "INSERT INTO classes (class_name, credits, grade) VALUES (?, ?, ?);";
const char *delete_student_sql = "DELETE FROM students WHERE id = ?;";
const char *delete_class_sql = "DELETE FROM classes WHERE id = ?;";
const char *insert_studentclases_sql = "INSERT INTO student_classes (student_id, class_id) VALUES (?, ?);";
const char *select_student_by_id_sql = "SELECT id, name, age FROM students WHERE id = ?;";
const char *select_class_by_id_sql = "SELECT id, class_name, credits, grade FROM classes WHERE id = ?;";
const char *select_student_classes_by_student_id_sql = "SELECT c.id, c.class_name, c.credits, c.grade FROM classes c JOIN student_classes sc ON c.id = sc.class_id WHERE sc.student_id = ?;";
const char *select_students_in_class_by_class_id_sql = "SELECT s.id, s.name, s.age FROM students s JOIN student_classes sc ON s.id = sc.student_id WHERE sc.class_id = ?;";
const char *select_all_students_sql = "SELECT id, name, age FROM students ORDER BY id;";
const char *select_all_classes_sql = "SELECT id, class_name, credits, grade FROM classes ORDER BY id;";
const char *select_available_classes_for_student_sql = "SELECT id, class_name, credits, grade FROM classes WHERE id NOT IN (SELECT class_id FROM student_classes WHERE student_id = ?) ORDER BY id;";
const char *update_student_sql = "UPDATE students SET name = ?, age = ? WHERE id = ?;";
const char *update_class_sql = "UPDATE classes SET class_name = ?, credits = ?, grade = ? WHERE id = ?;";

int insert_student(sqlite3 *db, const char *name, int age){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, insert_student_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, age);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

int update_student(sqlite3 *db, int id, const char *name, int age){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, update_student_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_text(stmt, 1, name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, age);
    sqlite3_bind_int(stmt, 3, id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

int delete_student(sqlite3 *db, int id){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, delete_student_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_int(stmt, 1, id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

int get_student_by_id(sqlite3 *db, int id, struct Student *student) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_student_by_id_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_int(stmt, 1, id);

    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        student->id = sqlite3_column_int(stmt, 0);

        const unsigned char *name = sqlite3_column_text(stmt, 1);
        if (name) {
            strncpy(student->name, (const char *)name, sizeof(student->name) - 1);
            student->name[sizeof(student->name) - 1] = '\0';
        } else {
            student->name[0] = '\0';
        }

        student->age = sqlite3_column_int(stmt, 2);

    } else {
        fprintf(stderr, "No student found with ID %d\n", id);
    }

    sqlite3_finalize(stmt);
    return rc;
}

int insert_class(sqlite3 *db, const char *class_name, int credits, double grade){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, insert_class_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }
    sqlite3_bind_text(stmt, 1, class_name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, credits);
    sqlite3_bind_double(stmt, 3, grade);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    
    return rc;
}

int update_class(sqlite3 *db, int id, const char *class_name, int credits, double grade){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, update_class_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_text(stmt, 1, class_name, -1, SQLITE_STATIC);
    sqlite3_bind_int(stmt, 2, credits);
    sqlite3_bind_double(stmt, 3, grade);
    sqlite3_bind_int(stmt, 4, id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

int delete_class(sqlite3 *db, int id){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, delete_class_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_int(stmt, 1, id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

int get_class_by_id(sqlite3 *db, int id, struct classes *class_info) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_class_by_id_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_int(stmt, 1, id);

    rc = sqlite3_step(stmt);
    if (rc == SQLITE_ROW) {
        class_info->id = sqlite3_column_int(stmt, 0);

        const unsigned char *class_name = sqlite3_column_text(stmt, 1);
        if (class_name) {
            strncpy(class_info->class_name, (const char *)class_name, sizeof(class_info->class_name) - 1);
            class_info->class_name[sizeof(class_info->class_name) - 1] = '\0';
        } else {
            class_info->class_name[0] = '\0';
        }

        class_info->credits = sqlite3_column_int(stmt, 2);
        class_info->grade = sqlite3_column_double(stmt, 3);

    } else {
        fprintf(stderr, "No class found with ID %d\n", id);
    }
    sqlite3_finalize(stmt);
    return rc;
}

int insert_student_class(sqlite3 *db, int student_id, int class_id){
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, insert_studentclases_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }
    sqlite3_bind_int(stmt, 1, student_id);
    sqlite3_bind_int(stmt, 2, class_id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }
    sqlite3_finalize(stmt);
    
    return rc;
}

int delete_student_class(sqlite3 *db, int student_id, int class_id){
    sqlite3_stmt *stmt;
    const char *delete_studentclass_sql = "DELETE FROM student_classes WHERE student_id = ? AND class_id = ?;";
    int rc = sqlite3_prepare_v2(db, delete_studentclass_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return rc;
    }

    sqlite3_bind_int(stmt, 1, student_id);
    sqlite3_bind_int(stmt, 2, class_id);

    rc = sqlite3_step(stmt);
    if (rc != SQLITE_DONE) {
        fprintf(stderr, "Execution failed: %s\n", sqlite3_errmsg(db));
    }

    sqlite3_finalize(stmt);
    return rc;
}

// ===== NEW LIST RETRIEVAL FUNCTIONS =====

int get_all_students(sqlite3 *db, StudentListItem *students, int max_students) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_all_students_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    
    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_students) {
        students[count].id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        strncpy(students[count].name, name, 99);
        students[count].name[99] = '\0';
        students[count].age = sqlite3_column_int(stmt, 2);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int get_all_classes(sqlite3 *db, ClassListItem *classes, int max_classes) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_all_classes_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    
    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_classes) {
        classes[count].id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        strncpy(classes[count].class_name, name, 99);
        classes[count].class_name[99] = '\0';
        classes[count].credits = sqlite3_column_int(stmt, 2);
        classes[count].grade = sqlite3_column_double(stmt, 3);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int get_student_classes(sqlite3 *db, int student_id, ClassListItem *classes, int max_classes) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_student_classes_by_student_id_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    
    sqlite3_bind_int(stmt, 1, student_id);
    
    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_classes) {
        classes[count].id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        strncpy(classes[count].class_name, name, 99);
        classes[count].class_name[99] = '\0';
        classes[count].credits = sqlite3_column_int(stmt, 2);
        classes[count].grade = sqlite3_column_double(stmt, 3);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int get_students_in_class(sqlite3 *db, int class_id, StudentListItem *students, int max_students) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_students_in_class_by_class_id_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    
    sqlite3_bind_int(stmt, 1, class_id);
    
    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_students) {
        students[count].id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        strncpy(students[count].name, name, 99);
        students[count].name[99] = '\0';
        students[count].age = sqlite3_column_int(stmt, 2);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int get_available_classes_for_student(sqlite3 *db, int student_id, ClassListItem *classes, int max_classes) {
    sqlite3_stmt *stmt;
    int rc = sqlite3_prepare_v2(db, select_available_classes_for_student_sql, -1, &stmt, 0);
    if (rc != SQLITE_OK) {
        fprintf(stderr, "Failed to prepare statement: %s\n", sqlite3_errmsg(db));
        return 0;
    }
    
    sqlite3_bind_int(stmt, 1, student_id);
    
    int count = 0;
    while (sqlite3_step(stmt) == SQLITE_ROW && count < max_classes) {
        classes[count].id = sqlite3_column_int(stmt, 0);
        const char *name = (const char *)sqlite3_column_text(stmt, 1);
        strncpy(classes[count].class_name, name, 99);
        classes[count].class_name[99] = '\0';
        classes[count].credits = sqlite3_column_int(stmt, 2);
        classes[count].grade = sqlite3_column_double(stmt, 3);
        count++;
    }
    sqlite3_finalize(stmt);
    return count;
}

int initialize_database(sqlite3 *db) {
    char *err_msg = 0;
    
    const char *create_statements[] = {
        "CREATE TABLE IF NOT EXISTS students (id INTEGER PRIMARY KEY AUTOINCREMENT, name TEXT NOT NULL, age INTEGER);",
        "CREATE TABLE IF NOT EXISTS classes (id INTEGER PRIMARY KEY AUTOINCREMENT, class_name TEXT NOT NULL, credits INTEGER, grade REAL);",
        "CREATE TABLE IF NOT EXISTS student_classes (student_id INTEGER NOT NULL, class_id INTEGER NOT NULL, PRIMARY KEY (student_id, class_id), FOREIGN KEY (student_id) REFERENCES students(id) ON DELETE CASCADE, FOREIGN KEY (class_id) REFERENCES classes(id) ON DELETE CASCADE);"
    };
    
    for (int i = 0; i < 3; i++) {
        int rc = sqlite3_exec(db, create_statements[i], 0, 0, &err_msg);
        if (rc != SQLITE_OK) {
            fprintf(stderr, "SQL error: %s\n", err_msg);
            sqlite3_free(err_msg);
            return rc;
        }
    }
    
    return 0;
}
