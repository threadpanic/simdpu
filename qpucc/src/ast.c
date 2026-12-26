#include "ast.h"

#include <stdlib.h>
#include <string.h>

typedef union Block {
    union Block *next;
    max_align_t align;
} Block;

static Block *pool;

void *pool_alloc(size_t size)
{
    Block *block = calloc(1, sizeof *block + size);
    if (!block) {
        fputs("qpucc: out of memory\n", stderr);
        exit(1);
    }
    block->next = pool;
    pool = block;
    return block + 1;
}

char *pool_string(const char *text, size_t length)
{
    char *copy = pool_alloc(length + 1);
    memcpy(copy, text, length);
    return copy;
}

void pool_free(void)
{
    while (pool) {
        Block *next = pool->next;
        free(pool);
        pool = next;
    }
}

Expr *literals;

Expr *new_expr(ExprKind kind, Pos pos)
{
    Expr *expr = pool_alloc(sizeof *expr);
    expr->kind = kind;
    expr->pos = pos;
    if (kind == EXPR_LITERAL) {
        expr->next_literal = literals;
        literals = expr;
    }
    return expr;
}

Expr *new_operator(ExprKind kind, Pos pos, Expr *left, Expr *right)
{
    Expr *expr = new_expr(kind, pos);
    expr->left = left;
    expr->right = right;
    return expr;
}

Stmt *new_stmt(StmtKind kind, Pos pos)
{
    Stmt *stmt = pool_alloc(sizeof *stmt);
    stmt->kind = kind;
    stmt->pos = pos;
    return stmt;
}

/* A function written out once more, to change it. */

static Expr *copy_expr(const Expr *expr)
{
    Expr *copy;

    if (!expr)
        return NULL;
    copy = pool_alloc(sizeof *copy);
    *copy = *expr;
    if (copy->kind == EXPR_LITERAL) {
        copy->next_literal = literals;
        literals = copy;
    }
    copy->left = copy_expr(expr->left);
    copy->right = copy_expr(expr->right);
    copy->args = copy_expr(expr->args);
    copy->next = copy_expr(expr->next);
    return copy;
}

static Var *copy_vars(const Var *var)
{
    Var *copy;

    if (!var)
        return NULL;
    copy = pool_alloc(sizeof *copy);
    *copy = *var;
    copy->next = copy_vars(var->next);
    return copy;
}

static Stmt *copy_stmts(const Stmt *stmt)
{
    Stmt *copy;

    if (!stmt)
        return NULL;
    copy = pool_alloc(sizeof *copy);
    *copy = *stmt;
    copy->var = copy_vars(stmt->var);
    copy->place = copy_expr(stmt->place);
    copy->expr = copy_expr(stmt->expr);
    copy->args = copy_expr(stmt->args);
    copy->start = copy_stmts(stmt->start);
    copy->step = copy_stmts(stmt->step);
    copy->body = copy_stmts(stmt->body);
    copy->otherwise = copy_stmts(stmt->otherwise);
    copy->next = copy_stmts(stmt->next);
    return copy;
}

Function *copy_function(const Function *f)
{
    Function *copy = pool_alloc(sizeof *copy);
    *copy = *f;
    copy->params = copy_vars(f->params);
    copy->body = copy_stmts(f->body);
    copy->next = NULL;
    return copy;
}
