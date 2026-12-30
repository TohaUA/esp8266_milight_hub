import { z } from "zod";
import { schemas } from "@/api";

export type Settings = z.infer<typeof schemas.Settings>;
export type SettingsKey = keyof typeof schemas.Settings.shape;

/** What the hub sends in place of a stored password, and ignores when it receives it. */
export const REDACTED = "***";

const PASSWORD_FIELDS = [
  "admin_password",
  "mqtt_password",
  "wifi_password",
  "wifi_password_secondary",
] as const;

const WIFI_FIELDS: ReadonlySet<string> = new Set<SettingsKey>([
  "wifi_ssid",
  "wifi_password",
  "wifi_ssid_secondary",
  "wifi_password_secondary",
  "wifi_static_ip",
  "wifi_static_ip_gateway",
  "wifi_static_ip_netmask",
  "wifi_dns",
  "wifi_portal_on_fail",
]);

const passwordSchema = (
  schema: typeof schemas.Settings.shape.wifi_password
) =>
  schema
    .refine((value) => value !== REDACTED, `"${REDACTED}" cannot be used here`)
    .nullable();

/**
 * The API schema as the form uses it. A password is null while the stored one is unchanged, and
 * "" for no password. The hub would silently ignore a new password of "***", so refuse it.
 */
export const settingsFormSchema = schemas.Settings.extend({
  admin_password: schemas.Settings.shape.admin_password
    .refine((value) => value !== REDACTED, `"${REDACTED}" cannot be used here`)
    .nullable(),
  mqtt_password: passwordSchema(schemas.Settings.shape.mqtt_password),
  wifi_password: passwordSchema(schemas.Settings.shape.wifi_password),
  wifi_password_secondary: passwordSchema(
    schemas.Settings.shape.wifi_password_secondary
  ),
});

export type SettingsFormValues = z.infer<typeof settingsFormSchema>;

/** A cleared number field holds "" (NaN in the gateway editor): say what is expected instead. */
export const settingsErrorMap: z.ZodErrorMap = (issue, ctx) =>
  issue.code === z.ZodIssueCode.invalid_type &&
  (issue.expected === "number" || issue.expected === "integer")
    ? { message: "Enter a whole number" }
    : { message: ctx.defaultError };

const isEqual = (a: unknown, b: unknown) =>
  JSON.stringify(a) === JSON.stringify(b);

export const isSettingsKey = (key: string): key is SettingsKey =>
  key in schemas.Settings.shape;

export const settingLabel = (key: SettingsKey) =>
  key.replace(/_/g, " ").replace(/\b\w/g, (l) => l.toUpperCase());

/** Settings as received from the hub -> values for the form. */
export function toFormValues(settings: Settings): SettingsFormValues {
  const values: SettingsFormValues = { ...settings };
  for (const field of PASSWORD_FIELDS) {
    if (values[field] === REDACTED) {
      values[field] = null;
    }
  }
  return values;
}

/** The part of the form values to send: changed fields only, never an unchanged password. */
export function collectUpdate(
  values: SettingsFormValues,
  dirtyKeys: SettingsKey[]
): Partial<Settings> {
  const isUnchangedPassword = (key: SettingsKey) =>
    values[key] === null && (PASSWORD_FIELDS as readonly string[]).includes(key);

  return Object.fromEntries(
    dirtyKeys
      .filter((key) => !isUnchangedPassword(key))
      .map((key) => [key, values[key]])
  );
}

/** Settings after the hub accepted an update, with passwords redacted as the hub does. */
export function mergeSavedSettings(
  settings: Settings | null,
  update: Partial<Settings>
): Settings {
  const merged: Settings = { ...settings, ...update };
  for (const field of PASSWORD_FIELDS) {
    if (merged[field]) {
      merged[field] = REDACTED;
    }
  }
  return merged;
}

/**
 * Edits that must survive when the form gets new saved values. A field that was just sent counts
 * as an edit only if it was changed again while the save was running.
 */
export function pendingEdits(
  values: SettingsFormValues,
  dirtyKeys: SettingsKey[],
  sent: Partial<Settings> | null
): Partial<Settings> {
  const sentKeys = Object.keys(sent ?? {}).filter(isSettingsKey);
  const keys = [...new Set([...dirtyKeys, ...sentKeys])].filter(
    (key) => !(sent && key in sent && isEqual(values[key], sent[key]))
  );
  return collectUpdate(values, keys);
}

export const changesWifi = (update: Partial<Settings>) =>
  Object.keys(update).some((key) => WIFI_FIELDS.has(key));

/** The hub's own "error" text if it sent one, otherwise the network or HTTP error. */
export function saveErrorText(error: unknown): string {
  // POST /backup puts the reason in "message"
  const data = (error as any)?.response?.data;
  const hubError = data?.error ?? data?.message;
  if (typeof hubError === "string" && hubError) {
    return hubError;
  }
  return error instanceof Error ? error.message : "An unknown error occurred";
}

/** The hub's validation errors start with the field name: "packet_repeats: must be ...". */
export function saveErrorField(
  text: string,
  update: Partial<Settings>
): SettingsKey | null {
  const field = text.split(":", 1)[0];
  return isSettingsKey(field) && field in update ? field : null;
}

/** First message in a react-hook-form error, which is nested for array fields. */
export function fieldErrorText(error: any): string | undefined {
  if (!error || typeof error !== "object") {
    return undefined;
  }
  if (typeof error.message === "string") {
    return error.message;
  }
  for (const nested of Object.values(error)) {
    const text = fieldErrorText(nested);
    if (text) {
      return text;
    }
  }
  return undefined;
}
