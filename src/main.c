#include <stdlib.h>
#include <stdio.h>
#include <stdbool.h>
#include <locale.h>

size_t total_checks = 0;

typedef enum {
    SUCCESS,
    NO_ACTION,
    ERROR
} Return_Value;

typedef struct {
    float x;
    float y;
    float width;
    float height;
} Rectangle;

typedef struct {
    float x;
    float y;
} Vector2;

typedef struct {
    Vector2 position_current;
    Vector2 position_previous;
    Vector2 acceleration;
} Object;

typedef struct {
    Object* items;
    size_t count;
    size_t capacity;
} Object_Array;

typedef struct {
    Object** items;
    size_t count;
    size_t capacity;
} Object_Pointer_Array;

typedef struct Quadtree {
    Rectangle boundary;
    Object_Pointer_Array objects;
    size_t object_count_threshold;
    bool subdivided;
    struct Quadtree* north_west;
    struct Quadtree* north_east;
    struct Quadtree* south_west;
    struct Quadtree* south_east;
} Quadtree;

typedef struct {
    Object_Array objects;
    Quadtree* quadtree;
    size_t sub_step_count;
    Rectangle boundary;
} Solver;

float float_rand(void)
{
    return (float)arc4random() / ((float)RAND_MAX * 2.0f);
}

float clamp(const float value, const float min, const float max)
{
    if (min > value) {
        return min;
    }
    if (max < value) {
        return max;
    }
    return value;
}

bool rectangle_contains(const Rectangle rectangle, const Vector2 point)
{
    return rectangle.x <= point.x && (rectangle.x + rectangle.width) >= point.x && rectangle.y <= point.y && (rectangle.y + rectangle.height) >= point.y;
}

bool aabb(const Rectangle r1, const Rectangle r2)
{
    return r1.x <= (r2.x + r2.width) && (r1.x + r1.width) >= r2.x && r1.y <= (r2.y + r2.height) && (r1.y + r1.height) >= r2.y;
}

#define ARRAY_INIT_CAPACITY 256

Return_Value object_array_append(Object_Array* array, Object object)
{
    if (array->capacity <= array->count) {
        if (array->capacity == 0) {
            array->capacity = ARRAY_INIT_CAPACITY;
        }
        else {
            array->capacity *= 2;
        }
        Object* objects = (Object*)realloc(array->items, sizeof(Object) * array->capacity);
        if (!objects) {
            fprintf(stderr, "array failed to grow\n");
            return ERROR;
        }
        array->items = objects;
    }
    array->items[array->count++] = object;
    return SUCCESS;
}

Return_Value object_pointer_array_append(Object_Pointer_Array* array, Object* object)
{
    if (array->capacity <= array->count) {
        if (array->capacity == 0) {
            array->capacity = ARRAY_INIT_CAPACITY;
        }
        else {
            array->capacity *= 2;
        }
        Object** object_pointers = (Object**)realloc(array->items, sizeof(Object*) * array->capacity);
        if (!object_pointers) {
            fprintf(stderr, "array failed to grow\n");
            return ERROR;
        }
        array->items = object_pointers;
    }
    array->items[array->count++] = object;
    return SUCCESS;
}

Return_Value object_pointer_array_append_array(Object_Pointer_Array* array_1, Object_Pointer_Array* array_2)
{
    for (size_t i = 0; i < array_2->count; ++i) {
        if (object_pointer_array_append(array_1, array_2->items[i]) == ERROR) {
            return ERROR;
        }
    }
    return SUCCESS;
}

Quadtree* quadtree_new(const Rectangle boundary, const size_t threshold)
{
    Quadtree* quadtree = (Quadtree*)calloc(1, sizeof(Quadtree));
    if (!quadtree) {
        fprintf(stderr, "allocation error\n");
        return NULL;
    }
    quadtree->boundary = boundary;
    quadtree->object_count_threshold = threshold;
    return quadtree;
}

void quadtree_free(Quadtree* quadtree)
{
    if (!quadtree) {
        return;
    }
    if (quadtree->objects.items) {
        free(quadtree->objects.items);
    }
    if (quadtree->subdivided) {
        if (quadtree->north_west) {
            quadtree_free(quadtree->north_west);
        }
        if (quadtree->north_east) {
            quadtree_free(quadtree->north_east);
        }
        if (quadtree->south_west) {
            quadtree_free(quadtree->south_west);
        }
        if (quadtree->south_east) {
            quadtree_free(quadtree->south_east);
        }
    }
    free(quadtree);
}

Return_Value quadtree_subdivide(Quadtree* quadtree)
{
    if (quadtree->subdivided) {
        return NO_ACTION;
    }
    float half_width = quadtree->boundary.width / 2.0f;
    float half_height = quadtree->boundary.height / 2.0f;
    float x = quadtree->boundary.x;
    float y = quadtree->boundary.y;
    quadtree->north_west = quadtree_new((Rectangle){ x, y, half_width, half_height }, quadtree->object_count_threshold);
    quadtree->north_east = quadtree_new((Rectangle){ x + half_width, y, half_width, half_height }, quadtree->object_count_threshold);
    quadtree->south_west = quadtree_new((Rectangle){ x, y + half_height, half_width, half_height }, quadtree->object_count_threshold);
    quadtree->south_east = quadtree_new((Rectangle){ x + half_width, y + half_height, half_width, half_height }, quadtree->object_count_threshold);
    if (!quadtree->north_west || !quadtree->north_east || !quadtree->south_west || !quadtree->south_east) {
        return ERROR;
    }
    quadtree->subdivided = true;
    return SUCCESS;
}

Return_Value quadtree_redistribute(Quadtree* quadtree);
Return_Value quadtree_insert(Quadtree* quadtree, Object* object);

Return_Value quadtree_redistribute(Quadtree* quadtree)
{
    if (!quadtree->objects.items) {
        return NO_ACTION;
    }
    for (size_t i = 0; i < quadtree->objects.count; ++i) {
        if (quadtree_insert(quadtree, quadtree->objects.items[i]) == ERROR) {
            return ERROR;
        }
    }
    free(quadtree->objects.items);
    quadtree->objects.items = NULL;
    quadtree->objects.count = 0;
    quadtree->objects.capacity = 0;
    return SUCCESS;
}

Return_Value quadtree_insert(Quadtree* quadtree, Object* object)
{
    if (!rectangle_contains(quadtree->boundary, object->position_current)) {
        return NO_ACTION;
    }
    if (quadtree->subdivided) {
        if (quadtree_insert(quadtree->north_west, object) == ERROR) {
            return ERROR;
        }
        if (quadtree_insert(quadtree->north_east, object) == ERROR) {
            return ERROR;
        }
        if (quadtree_insert(quadtree->south_west, object) == ERROR) {
            return ERROR;
        }
        if (quadtree_insert(quadtree->south_east, object) == ERROR) {
            return ERROR;
        }
        return SUCCESS;
    }
    if (quadtree->object_count_threshold > quadtree->objects.count) {
        if (object_pointer_array_append(&quadtree->objects, object) == ERROR) {
            return ERROR;
        }
        return SUCCESS;
    }
    if (quadtree_subdivide(quadtree) == ERROR) {
        return ERROR;
    }
    if (quadtree_redistribute(quadtree) == ERROR) {
        return ERROR;
    }
    return quadtree_insert(quadtree, object);
}

Return_Value quadtree_query_recursive(Quadtree* quadtree, Rectangle query_boundary, Object_Pointer_Array* objects)
{
    if (!aabb(quadtree->boundary, query_boundary)) {
        return NO_ACTION;
    }
    if (quadtree->subdivided) {
        if (quadtree_query_recursive(quadtree->north_west, query_boundary, objects) == ERROR) {
            return ERROR;
        }
        if (quadtree_query_recursive(quadtree->north_east, query_boundary, objects) == ERROR) {
            return ERROR;
        }
        if (quadtree_query_recursive(quadtree->south_west, query_boundary, objects) == ERROR) {
            return ERROR;
        }
        if (quadtree_query_recursive(quadtree->south_east, query_boundary, objects) == ERROR) {
            return ERROR;
        }
    }
    if (object_pointer_array_append_array(objects, &quadtree->objects) == ERROR) {
        return ERROR;
    }
    return SUCCESS;
}

Return_Value quadtree_query(Quadtree* quadtree, Rectangle query_boundary, Object_Pointer_Array* objects)
{
    if (quadtree_query_recursive(quadtree, query_boundary, objects) == ERROR) {
        return ERROR;
    }
    Object_Pointer_Array temp = {0};
    for (size_t i = 0; i < objects->count; ++i) {
        ++total_checks;
        if (rectangle_contains(query_boundary, objects->items[i]->position_current)) {
            if (object_pointer_array_append(&temp, objects->items[i])) {
                return ERROR;
            }
        }
    }
    *objects = temp;
    return SUCCESS;
}

void quadtree_print_recursive(Quadtree* quadtree, const char* prefix, bool is_last, bool is_root)
{
    if (!is_root) {
        printf("%s", prefix);
        printf(is_last ? "└── " : "├── ");
    }
    if (is_root) {
        printf("root\n");
    }
    if (!quadtree->subdivided) {
        printf("leaf: %zu objects\n", quadtree->objects.count);
    }
    else {
        if (!is_root) {
            printf("node\n");
        }
        char new_prefix[1024];
        snprintf(new_prefix, sizeof(new_prefix), "%s%s", prefix, is_root ? "" : (is_last ? "    " : "│   "));
        quadtree_print_recursive(quadtree->north_west, new_prefix, false, false);
        quadtree_print_recursive(quadtree->north_east, new_prefix, false, false);
        quadtree_print_recursive(quadtree->south_west, new_prefix, false, false);
        quadtree_print_recursive(quadtree->south_east, new_prefix, true, false);
    }
}

void quadtree_print(Quadtree* quadtree)
{
    quadtree_print_recursive(quadtree, "", true, true);
}

Solver* solver_new(const Rectangle boundary, const size_t sub_step_count)
{
    Solver* solver = (Solver*)calloc(1, sizeof(Solver));
    if (!solver) {
        fprintf(stderr, "allocation error\n");
        return NULL;
    }
    solver->boundary = boundary;
    solver->sub_step_count = sub_step_count;
    return solver;
}

void solver_free(Solver* solver)
{
    free(solver);
}

Return_Value solver_add_object(Solver* solver, Object object)
{
    return object_array_append(&solver->objects, object);
}

Return_Value solver_update(Solver* solver, const size_t quadtree_subdivision_threshold)
{
    solver->quadtree = quadtree_new(solver->boundary, quadtree_subdivision_threshold);
    if (!solver->quadtree) {
        return ERROR;
    }
    for (size_t i = 0; i < solver->objects.count; ++i) {
        if (quadtree_insert(solver->quadtree, &solver->objects.items[i]) == ERROR) {
            quadtree_free(solver->quadtree);
            return ERROR;
        }
    }
    quadtree_print(solver->quadtree);
    for (size_t i = 0; i < solver->objects.count; ++i) {
        Object object = solver->objects.items[i];
        Vector2 position = object.position_current;
        Object_Pointer_Array objects = {0};
        Rectangle query_boundary = (Rectangle){ position.x - 1.0f, position.y - 1.0f, 2.0f, 2.0f };
        if (quadtree_query(solver->quadtree, query_boundary, &objects) == ERROR) {
            return ERROR;
        }
    }
    // printf("Objects found in: { %.2f, %.2f, %.2f, %.2f }\n", query_boundary.x, query_boundary.y, query_boundary.width, query_boundary.height);
    /* for (size_t i = 0; i < objects.count; ++i) {
        printf("object_%d = { %.2f, %.2f }\n", i, objects.items[i]->position_current.x, objects.items[i]->position_current.y);
    } */
    quadtree_free(solver->quadtree);
    return SUCCESS;
}

int main(void)
{
    setlocale(LC_ALL, "");
    Solver* solver = solver_new((Rectangle){ 0.0f, 0.0f, 250.0f, 250.0f }, 8);
    if (!solver) {
        return 1;
    }
    for (size_t i = 0; i < 1024; ++i) {
        Object object = {
            .position_current = (Vector2){ float_rand() * 250.0f, float_rand() * 250.0f },
            .acceleration = (Vector2){ 0.0f, 0.0f }
        };
        object.position_previous = object.position_current;
        if (solver_add_object(solver, object) == ERROR) {
            solver_free(solver);
            return 1;
        }
    }
    printf("global object count: %zu\n", solver->objects.count);
    if (solver_update(solver, 4)) {
        solver_free(solver);
        return 1;
    }
    /* for (size_t i = 0; i < solver->objects.count; ++i) {
        Object object = solver->objects.items[i];
        printf("%zu: { %.2f, %.2f }\n", i, object.position_current.x, object.position_current.y);
    } */
    solver_free(solver);
    printf("total checks = %zu\n", total_checks);
    return 0;
}
