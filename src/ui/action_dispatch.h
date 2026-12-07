/* Stable route.action dispatch (UI Action Contract v2 §0).
 * Every actionable control that goes through dispatch_action() in
 * main.c is named by an immutable "route.action" id with a typed
 * payload; never by translated caption, icon, or row index.
 * hl_action_resolve() maps an id to exactly one handler kind; an
 * unknown id is a development assertion / release blocker, never a
 * silent default route. */
#ifndef HL_ACTION_DISPATCH_H
#define HL_ACTION_DISPATCH_H
#include <stdint.h>
#include <string.h>

/* Helpers below are used by main.c and some tests, but not every
 * translation unit that includes this header. */
#if defined(__GNUC__) || defined(__clang__)
#define HL_MAYBE_UNUSED __attribute__((unused))
#else
#define HL_MAYBE_UNUSED
#endif

enum HlEntityKind {
    HL_ENT_NONE = 0, HL_ENT_CONTACT, HL_ENT_PRODUCT, HL_ENT_DOCUMENT,
    HL_ENT_JOURNAL, HL_ENT_CHEQUE, HL_ENT_CASH, HL_ENT_WAREHOUSE,
    HL_ENT_ACCOUNT, HL_ENT_USER, HL_ENT_LINE, HL_ENT_ROUTE
};

typedef struct {
    const char *action_id;   /* stable "route.action" */
    int entity_kind;         /* enum HlEntityKind */
    int64_t entity_id;       /* stable record id, 0 = none */
    const char *origin_route;
    int64_t line_id;
} HlActionPayload;

enum HlActionHandler {
    HL_ACT_NONE = 0,
    HL_ACT_NAV,              /* shell.nav-<route> */
    HL_ACT_SHELL,            /* lock/logout/theme/backup/notifications/avatar/sidebar */
    HL_ACT_DASHBOARD,
    HL_ACT_PRIMARY,          /* page primary (cash.new, sales.new, ...) */
    HL_ACT_ROW_DETAIL,
    HL_ACT_ROW_EDIT,
    HL_ACT_ROW_ARCHIVE,
    HL_ACT_ROW_DUPLICATE,
    HL_ACT_ROW_VOID,
    HL_ACT_ROW_DELETE,
    HL_ACT_ROW_KARDEX,
    HL_ACT_ROW_SETTLE,       /* cheque lifecycle transition */
    HL_ACT_CONTACT,
    HL_ACT_DETAIL,           /* invoice-view.* */
    HL_ACT_FORM_SAVE,
    HL_ACT_INVOICE_POST,
    HL_ACT_INVOICE_DRAFT,
    HL_ACT_PICKER,
    HL_ACT_APPEARANCE,
    HL_ACT_CONFIRM,
    HL_ACT_CANCEL,
    HL_ACT_ONBOARDING,
    HL_ACT_NETWORKING
};

typedef struct { const char *id; int handler; } HlActionDef;

/* Registry of dispatchable actions implemented in this build. The full
 * 821-action contract inventory + status lives in UI_ACTION_MATRIX.md /
 * ui_actions.json; actions not listed here are not dispatchable and
 * must not be presented as working controls. */
static const HlActionDef HL_ACTIONS[] = {
    {"shell.search", HL_ACT_SHELL}, {"shell.theme", HL_ACT_SHELL},
    {"shell.backup", HL_ACT_SHELL}, {"shell.avatar", HL_ACT_SHELL},
    {"shell.profile", HL_ACT_SHELL},
    {"shell.lock", HL_ACT_SHELL}, {"shell.logout", HL_ACT_SHELL},
    {"shell.notifications", HL_ACT_SHELL},
    {"shell.sidebar-toggle", HL_ACT_SHELL},
    {"shell.overview", HL_ACT_NAV},
    {"dashboard.new-sale", HL_ACT_DASHBOARD},
    {"dashboard.new-purchase", HL_ACT_DASHBOARD},
    {"dashboard.receipt", HL_ACT_DASHBOARD},
    {"dashboard.return", HL_ACT_DASHBOARD},
    {"dashboard.new-product", HL_ACT_DASHBOARD},
    {"dashboard.net-sales", HL_ACT_DASHBOARD},
    {"dashboard.receivables", HL_ACT_DASHBOARD},
    {"dashboard.payables", HL_ACT_DASHBOARD},
    {"dashboard.stock-value", HL_ACT_DASHBOARD},
    {"dashboard.low-stock", HL_ACT_DASHBOARD},
    {"dashboard.overdue", HL_ACT_DASHBOARD},
    {"dashboard.refresh", HL_ACT_DASHBOARD},
    {"cash.new", HL_ACT_PRIMARY}, {"cash.transfer", HL_ACT_PRIMARY},
    {"sales.new", HL_ACT_PRIMARY}, {"purchases.new", HL_ACT_PRIMARY},
    {"returns.new", HL_ACT_PRIMARY}, {"contacts.new", HL_ACT_PRIMARY},
    {"products.new", HL_ACT_PRIMARY}, {"payments.new", HL_ACT_PRIMARY},
    {"expenses.new", HL_ACT_PRIMARY}, {"cheques.new", HL_ACT_PRIMARY},
    {"journal.new", HL_ACT_PRIMARY}, {"warehouses.new", HL_ACT_PRIMARY},
    {"accounts.new", HL_ACT_PRIMARY}, {"users.new", HL_ACT_PRIMARY},
    {"inventory.adjust", HL_ACT_PRIMARY},
    {"backup.new", HL_ACT_PRIMARY}, {"print.print", HL_ACT_PRIMARY},
    {"reports.export-report", HL_ACT_PRIMARY},
    {"contact.new-sale", HL_ACT_CONTACT},
    {"contact.new-purchase", HL_ACT_CONTACT},
    {"contact.edit", HL_ACT_CONTACT},
    {"contact.receive", HL_ACT_CONTACT},
    {"contact.pay", HL_ACT_CONTACT},
    {"contact.return", HL_ACT_CONTACT},
    {"contact.ledger-tab", HL_ACT_CONTACT},
    {"contact.invoices-tab", HL_ACT_CONTACT},
    {"contact.payments-tab", HL_ACT_CONTACT},
    {"contact.returns-tab", HL_ACT_CONTACT},
    {"contact.info-tab", HL_ACT_CONTACT},
    {"contact.detail", HL_ACT_CONTACT},
    {"contact.overview", HL_ACT_CONTACT},
    {"invoice-view.correct", HL_ACT_DETAIL},
    {"invoice-view.return", HL_ACT_DETAIL},
    {"invoice-view.print", HL_ACT_DETAIL},
    {"invoice-view.void", HL_ACT_DETAIL},
    {"invoice-view.settle", HL_ACT_DETAIL},
    {"invoice-view.source", HL_ACT_DETAIL},
    {"invoice-view.duplicate", HL_ACT_DETAIL},
    {"invoice-view.delete", HL_ACT_DETAIL},
    {"invoice-view.history", HL_ACT_DETAIL},
    {"picker.select", HL_ACT_PICKER},
    {"picker.cancel", HL_ACT_PICKER},
    {"shell.zoom-in", HL_ACT_APPEARANCE},
    {"shell.zoom-out", HL_ACT_APPEARANCE},
    {"shell.zoom-reset", HL_ACT_APPEARANCE},
    {"appearance.zoom", HL_ACT_APPEARANCE},
    {"appearance.zoom-plus", HL_ACT_APPEARANCE},
    {"appearance.zoom-minus", HL_ACT_APPEARANCE},
    {"appearance.zoom-preset", HL_ACT_APPEARANCE},
    {"appearance.apply", HL_ACT_APPEARANCE},
    {"appearance.save-close", HL_ACT_APPEARANCE},
    {"appearance.cancel", HL_ACT_APPEARANCE},
    {"appearance.reset", HL_ACT_APPEARANCE},
    {"appearance.export", HL_ACT_APPEARANCE},
    {"appearance.import", HL_ACT_APPEARANCE},
    {"welcome.new", HL_ACT_ONBOARDING},
    {"welcome.connect", HL_ACT_ONBOARDING},
    {"welcome.restore", HL_ACT_ONBOARDING},
    {"welcome.exit", HL_ACT_ONBOARDING},
    {"business.name", HL_ACT_ONBOARDING},
    {"business.owner", HL_ACT_ONBOARDING},
    {"business.tax", HL_ACT_ONBOARDING},
    {"business.phone", HL_ACT_ONBOARDING},
    {"business.address", HL_ACT_ONBOARDING},
    {"business.next", HL_ACT_ONBOARDING},
    {"business.back", HL_ACT_ONBOARDING},
    {"business.cancel", HL_ACT_ONBOARDING},
    {"fiscal.start", HL_ACT_ONBOARDING},
    {"fiscal.end", HL_ACT_ONBOARDING},
    {"fiscal.currency", HL_ACT_ONBOARDING},
    {"fiscal.display", HL_ACT_ONBOARDING},
    {"fiscal.calendar", HL_ACT_ONBOARDING},
    {"fiscal.next", HL_ACT_ONBOARDING},
    {"fiscal.back", HL_ACT_ONBOARDING},
    {"fiscal.cancel", HL_ACT_ONBOARDING},
    {"warehouse.warehouse", HL_ACT_ONBOARDING},
    {"warehouse.cash", HL_ACT_ONBOARDING},
    {"warehouse.next", HL_ACT_ONBOARDING},
    {"warehouse.back", HL_ACT_ONBOARDING},
    {"warehouse.cancel", HL_ACT_ONBOARDING},
    {"admin.name", HL_ACT_ONBOARDING},
    {"admin.username", HL_ACT_ONBOARDING},
    {"admin.mode", HL_ACT_ONBOARDING},
    {"admin.password", HL_ACT_ONBOARDING},
    {"admin.password.visibility", HL_ACT_ONBOARDING},
    {"admin.confirm", HL_ACT_ONBOARDING},
    {"admin.confirm.visibility", HL_ACT_ONBOARDING},
    {"admin.next", HL_ACT_ONBOARDING},
    {"admin.back", HL_ACT_ONBOARDING},
    {"admin.cancel", HL_ACT_ONBOARDING},
    {"recovery-key.key", HL_ACT_ONBOARDING},
    {"recovery-key.ack", HL_ACT_ONBOARDING},
    {"recovery-key.copy", HL_ACT_ONBOARDING},
    {"recovery-key.save", HL_ACT_ONBOARDING},
    {"recovery-key.next", HL_ACT_ONBOARDING},
    {"recovery-key.back", HL_ACT_ONBOARDING},
    {"backup.path", HL_ACT_ONBOARDING},
    {"backup.auto", HL_ACT_ONBOARDING},
    {"backup.theme", HL_ACT_ONBOARDING},
    {"backup.language", HL_ACT_ONBOARDING},
    {"backup.browse", HL_ACT_ONBOARDING},
    {"backup.next", HL_ACT_ONBOARDING},
    {"backup.back", HL_ACT_ONBOARDING},
    {"backup.cancel", HL_ACT_ONBOARDING},
    {"review.summary", HL_ACT_ONBOARDING},
    {"review.ack", HL_ACT_ONBOARDING},
    {"review.create", HL_ACT_ONBOARDING},
    {"review.back", HL_ACT_ONBOARDING},
    {"review.cancel", HL_ACT_ONBOARDING},
    {"success.start", HL_ACT_ONBOARDING},
    {"login.business", HL_ACT_ONBOARDING},
    {"login.username", HL_ACT_ONBOARDING},
    {"login.password", HL_ACT_ONBOARDING},
    {"login.password.visibility", HL_ACT_ONBOARDING},
    {"login.remember", HL_ACT_ONBOARDING},
    {"login.submit", HL_ACT_ONBOARDING},
    {"login.remove", HL_ACT_ONBOARDING},
    {"login.exit", HL_ACT_ONBOARDING},
    {"login-error.username", HL_ACT_ONBOARDING},
    {"login-error.password", HL_ACT_ONBOARDING},
    {"login-error.password.visibility", HL_ACT_ONBOARDING},
    {"login-error.retry", HL_ACT_ONBOARDING},
    {"login-error.remove", HL_ACT_ONBOARDING},
    {"remove-password.method", HL_ACT_ONBOARDING},
    {"remove-password.secret", HL_ACT_ONBOARDING},
    {"remove-password.secret.visibility", HL_ACT_ONBOARDING},
    {"remove-password.verify", HL_ACT_ONBOARDING},
    {"remove-password.cancel", HL_ACT_ONBOARDING},
    {"confirm-remove.ack", HL_ACT_ONBOARDING},
    {"confirm-remove.remove", HL_ACT_ONBOARDING},
    {"confirm-remove.cancel", HL_ACT_ONBOARDING},
    {"removed.continue", HL_ACT_ONBOARDING},
    {"no-password.user", HL_ACT_ONBOARDING},
    {"no-password.continue", HL_ACT_ONBOARDING},
    {"no-password.exit", HL_ACT_ONBOARDING},
    {"security.set", HL_ACT_ONBOARDING},
    {"security.change", HL_ACT_ONBOARDING},
    {"security.remove", HL_ACT_ONBOARDING},
    {"security.rotate", HL_ACT_ONBOARDING},
    {"security.lock", HL_ACT_ONBOARDING},
    {"security.back", HL_ACT_ONBOARDING},
    {"set-password.new", HL_ACT_ONBOARDING},
    {"set-password.new.visibility", HL_ACT_ONBOARDING},
    {"set-password.confirm", HL_ACT_ONBOARDING},
    {"set-password.confirm.visibility", HL_ACT_ONBOARDING},
    {"set-password.save", HL_ACT_ONBOARDING},
    {"set-password.cancel", HL_ACT_ONBOARDING},
    {"change-password.current", HL_ACT_ONBOARDING},
    {"change-password.current.visibility", HL_ACT_ONBOARDING},
    {"change-password.new", HL_ACT_ONBOARDING},
    {"change-password.new.visibility", HL_ACT_ONBOARDING},
    {"change-password.confirm", HL_ACT_ONBOARDING},
    {"change-password.confirm.visibility", HL_ACT_ONBOARDING},
    {"change-password.save", HL_ACT_ONBOARDING},
    {"change-password.cancel", HL_ACT_ONBOARDING},
    {"restore.file", HL_ACT_ONBOARDING},
    {"restore.secret", HL_ACT_ONBOARDING},
    {"restore.secret.visibility", HL_ACT_ONBOARDING},
    {"restore.inspect", HL_ACT_ONBOARDING},
    {"restore.back", HL_ACT_ONBOARDING},
    {"restore-review.summary", HL_ACT_ONBOARDING},
    {"restore-review.ack", HL_ACT_ONBOARDING},
    {"restore-review.restore", HL_ACT_ONBOARDING},
    {"restore-review.back", HL_ACT_ONBOARDING},
    {"cancel-setup.stay", HL_ACT_ONBOARDING},
    {"cancel-setup.discard", HL_ACT_ONBOARDING},
    {"dashboard.security", HL_ACT_ONBOARDING},
    {"dashboard.logout", HL_ACT_ONBOARDING},
    {"security.rotate-auth.current", HL_ACT_ONBOARDING},
    {"security.rotate-auth.verify", HL_ACT_ONBOARDING},
    {"security.rotate-auth.cancel", HL_ACT_ONBOARDING},
    {"startup-error.retry", HL_ACT_ONBOARDING},
    {"startup-error.choose", HL_ACT_ONBOARDING},
    {"startup-error.restore", HL_ACT_ONBOARDING},
    {"startup-error.exit", HL_ACT_ONBOARDING},
    {"operation-error.retry", HL_ACT_ONBOARDING},
    {"operation-error.dismiss", HL_ACT_ONBOARDING},
    {"networking.host-toggle", HL_ACT_NETWORKING},
    {"networking.host-apply", HL_ACT_NETWORKING},
    {"networking.probe", HL_ACT_NETWORKING},
    {"networking.confirm-fingerprint", HL_ACT_NETWORKING},
    {"networking.connect", HL_ACT_NETWORKING},
    {"networking.disconnect", HL_ACT_NETWORKING},
    {"networking.local-mode", HL_ACT_NETWORKING},
    {"networking.disconnect-client", HL_ACT_NETWORKING},
    {"connect-host.probe", HL_ACT_NETWORKING},
    {"connect-host.confirm-fingerprint", HL_ACT_NETWORKING},
    {"connect-host.connect", HL_ACT_NETWORKING},
    {"connect-host.local-mode", HL_ACT_NETWORKING},
    {"connect-host.exit", HL_ACT_NETWORKING},
    {"shell.window-close", HL_ACT_ONBOARDING},
    {"shell.window-minimize", HL_ACT_ONBOARDING},
    {"shell.window-maximize", HL_ACT_ONBOARDING},
    {"confirm-dialog.confirm", HL_ACT_CONFIRM},
    {"confirm-dialog.cancel", HL_ACT_CANCEL},
    {"dirty-dialog.stay", HL_ACT_CANCEL},
    {"dirty-dialog.discard", HL_ACT_CONFIRM},
};

/* Row actions are generated as "<route>.detail" etc. for list routes;
 * they resolve by suffix to one handler, payload carries entity id. */
static int hl_action_resolve(const char *id, int *handler_out) {
    if (!id || !*id) return 0;
    if (strncmp(id, "shell.nav-", 10) == 0) {
        if (handler_out) *handler_out = HL_ACT_NAV;
        return 1;
    }
    for (size_t i = 0; i < sizeof HL_ACTIONS / sizeof HL_ACTIONS[0]; i++)
        if (strcmp(HL_ACTIONS[i].id, id) == 0) {
            if (handler_out) *handler_out = HL_ACTIONS[i].handler;
            return 1;
        }
    static const struct { const char *suffix; int handler; } ROW[] = {
        {".detail", HL_ACT_ROW_DETAIL}, {".edit", HL_ACT_ROW_EDIT},
        {".archive", HL_ACT_ROW_ARCHIVE},
        {".reactivate", HL_ACT_ROW_ARCHIVE},
        {".duplicate", HL_ACT_ROW_DUPLICATE},
        {".void", HL_ACT_ROW_VOID}, {".delete", HL_ACT_ROW_DELETE},
        {".kardex", HL_ACT_ROW_KARDEX},
        {".settle", HL_ACT_ROW_SETTLE},
        {".save", HL_ACT_FORM_SAVE},
        {".primary", HL_ACT_INVOICE_POST},
        {".save-draft", HL_ACT_INVOICE_DRAFT},
        {".overview", HL_ACT_NAV},
    };
    const char *dot = strchr(id, '.');
    if (!dot || dot == id) return 0;
    for (size_t i = 0; i < sizeof ROW / sizeof ROW[0]; i++)
        if (strcmp(dot, ROW[i].suffix) == 0) {
            if (handler_out) *handler_out = ROW[i].handler;
            return 1;
        }
    return 0;
}

/* Editor route for correcting/editing a document by its actual kind
 * (HL_DOC_* values from helium.h). NULL = no editor (payment, expense,
 * manual journal, ...): correction must not hardwire sale-edit. */
static HL_MAYBE_UNUSED const char *hl_editor_route_for_doc_kind(int kind) {
    switch (kind) {
    case 1: return "sale-edit";       /* HL_DOC_SALE */
    case 2: return "purchase-edit";   /* HL_DOC_PURCHASE */
    case 3: case 4: return "return-edit";
    case 5: return "quotation";       /* HL_DOC_QUOTATION */
    default: return NULL;
    }
}
/* Read-only detail route by actual document kind. */
static HL_MAYBE_UNUSED const char *hl_detail_route_for_doc_kind(int kind) {
    switch (kind) {
    case 1: case 2: case 3: case 4: case 5: case 6: case 7:
        return "invoice-view";
    case 11: return "journal-detail"; /* manual journal: read-only */
    default: return "invoice-view";
    }
}
#endif
