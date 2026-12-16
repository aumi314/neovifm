#include <stic.h>

#include <stdlib.h>
#include <string.h>

#include <test-utils.h>

#include "../../src/neovifm/workspace_session.h"
#include "../../src/neovifm/snapshot_json.h"
#include "../../src/utils/parson.h"

static size_t
entry_index(const nv_pane_snapshot_t *snapshot, const char name[])
{
	for(size_t i = 0U; i < snapshot->entry_count; ++i)
	{
		if(strcmp(snapshot->entries[i].name_display, name) == 0)
			return i;
	}
	return snapshot->entry_count;
}

static const nv_pane_entry_t *
entry_by_name(const nv_pane_snapshot_t *snapshot, const char name[])
{
	const size_t index = entry_index(snapshot, name);
	return index < snapshot->entry_count ? &snapshot->entries[index] : NULL;
}

static int
set_filter(nv_workspace_session_t *session, const char pattern[], int invert,
		nv_snapshot_error_t *error)
{
	nv_session_command_t command = {
		.kind = NV_SESSION_SET_FILTER,
		.filter_pattern = strdup(pattern),
		.filter_invert = invert,
		.owns_filter_fields = 1,
	};
	const int result = nv_workspace_session_apply(session, &command, error);
	nv_session_command_free(&command);
	return result;
}

TEST(session_filter_matches_substring_and_glob_case_insensitively)
{
	const char *const left = SANDBOX_PATH "/filter-left";
	const char *const right = SANDBOX_PATH "/filter-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/filter-left/alpha.txt", "a");
	make_file(SANDBOX_PATH "/filter-left/Beta.log", "b");
	make_file(SANDBOX_PATH "/filter-left/gamma.md", "g");
	make_file(SANDBOX_PATH "/filter-left/delta.txt", "d");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_int_equal(4, session.left.entry_count);

	assert_success(set_filter(&session, "ALPHA", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "alpha.txt"));
	assert_int_equal(3, session.left.filtered_count);
	assert_true(session.left.filter_active);
	assert_string_equal("ALPHA", session.left.filter_pattern);
	assert_int_equal(0, session.left.filter_invert);

	assert_success(set_filter(&session, "*.log", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "Beta.log"));
	assert_int_equal(3, session.left.filtered_count);

	assert_success(set_filter(&session, "?????.md", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "gamma.md"));

	assert_success(set_filter(&session, "[a-c]*", 0, &error));
	assert_int_equal(2, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "alpha.txt"));
	assert_non_null(entry_by_name(&session.left, "Beta.log"));

	assert_success(set_filter(&session, "*.txt", 1, &error));
	assert_int_equal(2, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "Beta.log"));
	assert_non_null(entry_by_name(&session.left, "gamma.md"));
	assert_null(entry_by_name(&session.left, "alpha.txt"));
	assert_true(session.left.filter_invert);
	assert_int_equal(2, session.left.filtered_count);

	assert_success(set_filter(&session, "", 0, &error));
	assert_int_equal(4, session.left.entry_count);
	assert_int_equal(0, session.left.filtered_count);
	assert_false(session.left.filter_active);
	assert_null(session.left.filter_pattern);
	assert_int_equal(0, session.left.filter_invert);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/filter-left/alpha.txt");
	remove_file(SANDBOX_PATH "/filter-left/Beta.log");
	remove_file(SANDBOX_PATH "/filter-left/gamma.md");
	remove_file(SANDBOX_PATH "/filter-left/delta.txt");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_filter_combines_with_hidden_and_clamps_cursor)
{
	const char *const left = SANDBOX_PATH "/filter-hidden-left";
	const char *const right = SANDBOX_PATH "/filter-hidden-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/filter-hidden-left/.secret", "h");
	make_file(SANDBOX_PATH "/filter-hidden-left/keep.txt", "k");
	make_file(SANDBOX_PATH "/filter-hidden-left/skip.log", "s");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SELECT_ENTRY, .pane = NV_SESSION_LEFT,
		.entry_index = entry_index(&session.left, "skip.log"),
	}, &error));
	assert_string_equal("skip.log",
			session.left.entries[session.left.cursor].name_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN, .hidden_mode = NV_SESSION_HIDDEN_HIDE,
	}, &error));
	assert_int_equal(2, session.left.entry_count);
	assert_int_equal(1, session.left.filtered_count);
	assert_true(session.left.filter_active);
	assert_string_equal("skip.log",
			session.left.entries[session.left.cursor].name_display);

	assert_success(set_filter(&session, "*.txt", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "keep.txt"));
	assert_int_equal(2, session.left.filtered_count);
	assert_int_equal(0, session.left.cursor);
	assert_true(session.left.filter_active);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_TOGGLE_HIDDEN,
		.hidden_mode = NV_SESSION_HIDDEN_SHOW,
	}, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(2, session.left.filtered_count);
	assert_true(session.left.show_hidden);

	assert_success(set_filter(&session, "nomatch", 0, &error));
	assert_int_equal(0, session.left.entry_count);
	assert_int_equal(-1, session.left.cursor);
	assert_int_equal(3, session.left.filtered_count);
	assert_true(session.left.filter_active);

	assert_success(set_filter(&session, "", 0, &error));
	assert_int_equal(3, session.left.entry_count);
	assert_int_equal(0, session.left.filtered_count);
	assert_false(session.left.filter_active);
	assert_true(session.left.cursor >= 0);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/filter-hidden-left/.secret");
	remove_file(SANDBOX_PATH "/filter-hidden-left/keep.txt");
	remove_file(SANDBOX_PATH "/filter-hidden-left/skip.log");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_filter_is_per_tab_and_pane)
{
	const char *const left = SANDBOX_PATH "/filter-tab-left";
	const char *const right = SANDBOX_PATH "/filter-tab-right";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/filter-tab-left/alpha.txt", "a");
	make_file(SANDBOX_PATH "/filter-tab-left/beta.log", "b");
	make_file(SANDBOX_PATH "/filter-tab-right/alpha.txt", "a");
	make_file(SANDBOX_PATH "/filter-tab-right/beta.log", "b");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(set_filter(&session, "*.txt", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_int_equal(2, session.right.entry_count);
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);

	const uint64_t first_id = nv_workspace_session_tab_id(&session,
			NV_SESSION_LEFT, 0U);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_NEW_TAB, .pane = NV_SESSION_LEFT,
	}, &error));
	assert_string_equal("*.txt", session.left.filter_pattern);
	assert_success(set_filter(&session, "*.log", 0, &error));
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "beta.log"));

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_ACTIVATE_TAB, .pane = NV_SESSION_LEFT,
		.tab_id = first_id,
	}, &error));
	assert_string_equal("*.txt", session.left.filter_pattern);
	assert_int_equal(1, session.left.entry_count);
	assert_non_null(entry_by_name(&session.left, "alpha.txt"));

	nv_session_command_t right_filter = {
		.kind = NV_SESSION_SET_FILTER,
		.has_pane = 1,
		.pane = NV_SESSION_RIGHT,
		.filter_pattern = strdup("alpha"),
		.owns_filter_fields = 1,
	};
	assert_success(nv_workspace_session_apply(&session, &right_filter, &error));
	nv_session_command_free(&right_filter);
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);
	assert_int_equal(1, session.right.entry_count);
	assert_non_null(entry_by_name(&session.right, "alpha.txt"));
	assert_string_equal("alpha", session.right.filter_pattern);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/filter-tab-left/alpha.txt");
	remove_file(SANDBOX_PATH "/filter-tab-left/beta.log");
	remove_file(SANDBOX_PATH "/filter-tab-right/alpha.txt");
	remove_file(SANDBOX_PATH "/filter-tab-right/beta.log");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_filter_state_persists_and_publishes_protocol_fields)
{
	const char *const left = SANDBOX_PATH "/filter-state-left";
	const char *const right = SANDBOX_PATH "/filter-state-right";
	const char *const state = SANDBOX_PATH "/filter-session-state.json";
	create_dir(left);
	create_dir(right);
	make_file(SANDBOX_PATH "/filter-state-left/alpha.txt", "a");
	make_file(SANDBOX_PATH "/filter-state-left/beta.log", "b");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(set_filter(&session, "*.txt", 1, &error));
	assert_success(nv_workspace_session_save_state(&session, state, &error));

	char *line = NULL;
	assert_success(nv_protocol_preview_workspace_session_snapshot_json(&session,
			4U, 2U, "command", &line));
	JSON_Value *const value = json_parse_string(line);
	assert_non_null(value);
	JSON_Object *const payload = json_object_get_object(json_value_get_object(value),
			"payload");
	JSON_Object *const pane = json_object_get_object(payload, "left");
	assert_string_equal("*.txt", json_object_get_string(pane, "filter_pattern"));
	assert_true(json_object_get_boolean(pane, "filter_invert"));
	assert_true(json_object_get_boolean(pane, "filter_active"));
	assert_int_equal(1, json_object_get_number(pane, "filtered_count"));
	json_value_free(value);
	nv_protocol_json_free(line);

	nv_workspace_session_t restored = {};
	assert_success(nv_workspace_session_init(right, left, &restored, &error));
	assert_int_equal(0, nv_workspace_session_load_state(&restored, state, &error));
	assert_string_equal("*.txt", restored.left.filter_pattern);
	assert_int_equal(1, restored.left.filter_invert);
	assert_true(restored.left.filter_active);
	assert_int_equal(1, restored.left.entry_count);
	assert_non_null(entry_by_name(&restored.left, "beta.log"));

	nv_workspace_session_free(&restored);
	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(state);
	remove_file(SANDBOX_PATH "/filter-state-left/alpha.txt");
	remove_file(SANDBOX_PATH "/filter-state-left/beta.log");
	remove_dir(left);
	remove_dir(right);
}

TEST(session_filter_rejects_invalid_command_input)
{
	const char *const left = SANDBOX_PATH "/filter-invalid-left";
	const char *const right = SANDBOX_PATH "/filter-invalid-right";
	create_dir(left);
	create_dir(right);
	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));

	char *const too_long = malloc(NV_SESSION_MAX_FILTER_BYTES + 2U);
	assert_non_null(too_long);
	memset(too_long, 'a', NV_SESSION_MAX_FILTER_BYTES + 1U);
	too_long[NV_SESSION_MAX_FILTER_BYTES + 1U] = '\0';
	nv_session_command_t command = {
		.kind = NV_SESSION_SET_FILTER,
		.filter_pattern = too_long,
	};
	assert_failure(nv_workspace_session_apply(&session, &command, &error));
	assert_string_equal("invalid-filter", error.code);
	free(too_long);

	nv_session_command_t missing = { .kind = NV_SESSION_SET_FILTER };
	assert_failure(nv_workspace_session_apply(&session, &missing, &error));
	assert_string_equal("invalid-filter", error.code);
	nv_session_command_t bad_invert = {
		.kind = NV_SESSION_SET_FILTER,
		.filter_pattern = "a",
		.filter_invert = 2,
	};
	assert_failure(nv_workspace_session_apply(&session, &bad_invert, &error));
	assert_string_equal("invalid-filter", error.code);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_dir(left);
	remove_dir(right);
}

/* vim: set tabstop=2 softtabstop=2 shiftwidth=2 noexpandtab cinoptions-=(0 : */
/* vim: set cinoptions+=t0 filetype=c : */
