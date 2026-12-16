#include <stic.h>

#include <stdio.h>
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

static char *
hex_encode(const char value[])
{
	static const char digits[] = "0123456789abcdef";
	const size_t length = strlen(value);
	char *const result = malloc(length*2U + 1U);
	if(result == NULL) return NULL;
	for(size_t i = 0U; i < length; ++i)
	{
		result[i*2U] = digits[((unsigned char)value[i]) >> 4U];
		result[i*2U + 1U] = digits[((unsigned char)value[i]) & 0x0fU];
	}
	result[length*2U] = '\0';
	return result;
}

TEST(session_marks_set_overwrite_jump_and_delete)
{
	const char *const left = SANDBOX_PATH "/marks-left";
	const char *const right = SANDBOX_PATH "/marks-right";
	const char *const child = SANDBOX_PATH "/marks-left/child";
	create_dir(left);
	create_dir(right);
	create_dir(child);
	make_file(SANDBOX_PATH "/marks-left/alpha.txt", "a");
	make_file(SANDBOX_PATH "/marks-left/beta.txt", "b");
	make_file(SANDBOX_PATH "/marks-left/child/inside.txt", "i");

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SELECT_ENTRY, .pane = NV_SESSION_LEFT,
		.entry_index = entry_index(&session.left, "beta.txt"),
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'a',
	}, &error));
	assert_string_equal(left, nv_workspace_session_mark_path(&session, 'a'));

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)"child",
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'b', .has_pane = 1,
		.pane = NV_SESSION_RIGHT,
	}, &error));
	assert_string_equal(right, nv_workspace_session_mark_path(&session, 'b'));
	assert_int_equal(NV_SESSION_LEFT, session.active_pane);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_JUMP_MARK, .mark = 'a',
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_string_equal("beta.txt",
			session.left.entries[session.left.cursor].name_display);
	uint64_t revision = session.left.snapshot_revision;

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_BACK,
	}, &error));
	assert_string_equal(child, session.left.cwd_display);
	assert_string_equal("inside.txt",
			session.left.entries[session.left.cursor].name_display);
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_HISTORY_FORWARD,
	}, &error));
	assert_string_equal(left, session.left.cwd_display);
	assert_true(session.left.snapshot_revision > revision);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'a',
	}, &error));
	assert_string_equal(left, nv_workspace_session_mark_path(&session, 'a'));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)child,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'a',
	}, &error));
	assert_string_equal(child, nv_workspace_session_mark_path(&session, 'a'));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_JUMP_MARK, .mark = 'a',
	}, &error));
	assert_string_equal(child, session.left.cwd_display);

	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_DELETE_MARK, .mark = 'a',
	}, &error));
	assert_null(nv_workspace_session_mark_path(&session, 'a'));
	assert_non_null(nv_workspace_session_mark_path(&session, 'b'));
	const uint64_t before_failure = session.left.snapshot_revision;
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_JUMP_MARK, .mark = 'a',
	}, &error));
	assert_string_equal("mark-not-set", error.code);
	assert_string_equal(child, session.left.cwd_display);
	assert_int_equal(before_failure, session.left.snapshot_revision);
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'A',
	}, &error));
	assert_string_equal("invalid-mark", error.code);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(SANDBOX_PATH "/marks-left/alpha.txt");
	remove_file(SANDBOX_PATH "/marks-left/beta.txt");
	remove_file(SANDBOX_PATH "/marks-left/child/inside.txt");
	remove_dir(child);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_marks_jump_to_missing_directory_is_recoverable)
{
	const char *const left = SANDBOX_PATH "/marks-missing-left";
	const char *const right = SANDBOX_PATH "/marks-missing-right";
	const char *const target = SANDBOX_PATH "/marks-missing-target";
	create_dir(left);
	create_dir(right);
	create_dir(target);

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)target,
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'm',
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_CHANGE_DIR, .change_dir_path = (char *)left,
	}, &error));
	remove_dir(target);
	const uint64_t before_failure = session.left.snapshot_revision;
	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_JUMP_MARK, .mark = 'm',
	}, &error));
	assert_string_equal("open-directory", error.code);
	assert_string_equal(left, session.left.cwd_display);
	assert_int_equal(before_failure, session.left.snapshot_revision);

	assert_failure(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_JUMP_MARK, .mark = 'z',
	}, &error));
	assert_string_equal("mark-not-set", error.code);

	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_dir(left);
	remove_dir(right);
}

TEST(session_marks_persist_publish_and_accept_legacy_state)
{
	const char *const left = SANDBOX_PATH "/marks-state-left";
	const char *const right = SANDBOX_PATH "/marks-state-right";
	const char *const state = SANDBOX_PATH "/marks-session-state.json";
	const char *const legacy_state = SANDBOX_PATH "/marks-legacy-state.json";
	create_dir(left);
	create_dir(right);

	nv_workspace_session_t session = {};
	nv_snapshot_error_t error = {};
	assert_success(nv_workspace_session_init(left, right, &session, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'a',
	}, &error));
	assert_success(nv_workspace_session_apply(&session, &(nv_session_command_t){
		.kind = NV_SESSION_SET_MARK, .mark = 'b', .has_pane = 1,
		.pane = NV_SESSION_RIGHT,
	}, &error));
	assert_success(nv_workspace_session_save_state(&session, state, &error));

	char *line = NULL;
	assert_success(nv_protocol_preview_workspace_session_snapshot_json(&session,
			5U, 3U, "command", &line));
	JSON_Value *const value = json_parse_string(line);
	assert_non_null(value);
	JSON_Object *const payload = json_object_get_object(
			json_value_get_object(value), "payload");
	JSON_Array *const marks = json_object_get_array(payload, "marks");
	assert_non_null(marks);
	assert_int_equal(2, json_array_get_count(marks));
	assert_string_equal("a", json_object_get_string(
			json_array_get_object(marks, 0U), "mark"));
	assert_string_equal(left, json_object_get_string(
			json_array_get_object(marks, 0U), "path_display"));
	assert_string_equal("b", json_object_get_string(
			json_array_get_object(marks, 1U), "mark"));
	assert_string_equal(right, json_object_get_string(
			json_array_get_object(marks, 1U), "path_display"));
	json_value_free(value);
	nv_protocol_json_free(line);

	nv_workspace_session_t restored = {};
	assert_success(nv_workspace_session_init(right, left, &restored, &error));
	assert_int_equal(0, nv_workspace_session_load_state(&restored, state, &error));
	assert_string_equal(left, nv_workspace_session_mark_path(&restored, 'a'));
	assert_string_equal(right, nv_workspace_session_mark_path(&restored, 'b'));

	char *const left_hex = hex_encode(left);
	char *const right_hex = hex_encode(right);
	assert_non_null(left_hex);
	assert_non_null(right_hex);
	FILE *const file = fopen(legacy_state, "wb");
	assert_non_null(file);
	assert_true(fprintf(file,
			"{\"version\":1,\"active_pane\":\"left\","
			"\"left_tabs\":[{\"cwd_bytes_hex\":\"%s\",\"sort_key\":\"name\","
			"\"sort_descending\":false,\"show_hidden\":true}],"
			"\"right_tabs\":[{\"cwd_bytes_hex\":\"%s\",\"sort_key\":\"name\","
			"\"sort_descending\":false,\"show_hidden\":true}],"
			"\"left_active\":0,\"right_active\":0}",
			left_hex, right_hex) > 0);
	assert_int_equal(0, fclose(file));
	free(left_hex);
	free(right_hex);
	assert_int_equal(0, nv_workspace_session_load_state(&restored, legacy_state,
			&error));
	assert_null(nv_workspace_session_mark_path(&restored, 'a'));
	assert_null(nv_workspace_session_mark_path(&restored, 'b'));

	nv_workspace_session_free(&restored);
	nv_workspace_session_free(&session);
	nv_snapshot_error_free(&error);
	remove_file(state);
	remove_file(legacy_state);
	remove_dir(left);
	remove_dir(right);
}

/* vim: set tabstop=2 softtabstop=2 shiftwidth=2 noexpandtab cinoptions-=(0 : */
/* vim: set cinoptions+=t0 filetype=c : */
