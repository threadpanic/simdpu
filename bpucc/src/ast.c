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
        fputs("bpucc: out of memory\n", stderr);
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
