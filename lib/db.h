/* db.h: Declarations and SQL strings for DB operations */
#ifndef DB_H
#define DB_H

#include <sqlite3.h>
#include "student.h"
#include "classes.h"

extern const char *db_name;
extern const char *student_table;
extern const char *classes_table;
extern const char *create_student_table_sql;
extern const char *create_classes_table_sql;
extern const char *create_studen_classes_table_sql;
extern const char *insert_student_sql;
extern const char *insert_class_sql;
extern const char *delete_student_sql;
extern const char *delete_class_sql;
extern const char *insert_studentclases_sql;
extern const char *select_student_by_id_sql;
extern const char *select_class_by_id_sql;
extern const char *select_student_classes_by_student_id_sql;
extern const char *select_students_in_class_by_class_id_sql;
extern const char *select_all_students_sql;
extern const char *select_all_classes_sql;
extern const char *select_available_classes_for_student_sql;
extern const char *update_student_sql;
extern const char *update_class_sql;

// Data structures for list retrieval
typedef struct {
    int id;
    char name[100];
    int age;
} StudentListItem;

typedef struct {
    int id;
    char class_name[100];
    int credits;
    double grade;
} ClassListItem;

// Basic CRUD functions
int insert_student(sqlite3 *db, const char *name, int age);
int update_student(sqlite3 *db, int id, const char *name, int age);
int delete_student(sqlite3 *db, int id);
int get_student_by_id(sqlite3 *db, int id, struct Student *student);
int insert_class(sqlite3 *db, const char *class_name, int credits, double grade);
int update_class(sqlite3 *db, int id, const char *class_name, int credits, double grade);
int delete_class(sqlite3 *db, int id);
int get_class_by_id(sqlite3 *db, int id, struct classes *class_info);
int insert_student_class(sqlite3 *db, int student_id, int class_id);
int delete_student_class(sqlite3 *db, int student_id, int class_id);

// List retrieval functions
int get_all_students(sqlite3 *db, StudentListItem *students, int max_students);
int get_all_classes(sqlite3 *db, ClassListItem *classes, int max_classes);
int get_student_classes(sqlite3 *db, int student_id, ClassListItem *classes, int max_classes);
int get_students_in_class(sqlite3 *db, int class_id, StudentListItem *students, int max_students);
int get_available_classes_for_student(sqlite3 *db, int student_id, ClassListItem *classes, int max_classes);

// Initialize all tables
int initialize_database(sqlite3 *db);

#endif /* DB_H */
