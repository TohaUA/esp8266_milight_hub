import * as React from "react";
import { FormProvider, useForm } from "react-hook-form";
import { zodResolver } from "@hookform/resolvers/zod";
import {
  NavItem,
  SidebarPillNav,
} from "@/components/ui/sidebar-pill-nav";
import { useEffect, useRef, useState } from "react";
import { Skeleton } from "@/components/ui/skeleton";
import { MQTTSettings } from "./section-mqtt";
import { HardwareSettings } from "./section-hardware";
import { NetworkSettings } from "./section-network";
import { SystemSettings } from "./section-system";
import { RadioSettings } from "./section-radio";
import { StateSettings } from "./section-state";
import { UDPSettings } from "./section-udp";
import { useSettings } from "@/lib/settings";
import {
  changesWifi,
  collectUpdate,
  fieldErrorText,
  isSettingsKey,
  pendingEdits,
  saveErrorField,
  saveErrorText,
  settingLabel,
  Settings,
  settingsErrorMap,
  settingsFormSchema,
  SettingsFormValues,
  toFormValues,
} from "@/lib/settings-form";
import { Alert, AlertDescription, AlertTitle } from "@/components/ui/alert";
import { Button } from "@/components/ui/button";
import { useToast } from "@/hooks/use-toast";

const settingsNavItems: NavItem[] = [
  { title: "Network", id: "network" },
  { title: "Hardware", id: "hardware" },
  { title: "MQTT", id: "mqtt" },
  { title: "Radio", id: "radio" },
  { title: "State", id: "state" },
  { title: "UDP", id: "udp" },
  { title: "System", id: "system" },
];

// Asks before closing the tab or following a link to another page of the UI. Null: no question.
function useLeaveWarning(question: string | null) {
  useEffect(() => {
    if (!question) return;

    const onBeforeUnload = (e: BeforeUnloadEvent) => e.preventDefault();
    const onClick = (e: MouseEvent) => {
      if (e.metaKey || e.ctrlKey || e.shiftKey) return;
      const link = (e.target as Element).closest("a[href^='#']");
      if (!link || link.getAttribute("href") === window.location.hash) return;
      if (!window.confirm(question)) {
        e.preventDefault();
        e.stopPropagation();
      }
    };

    window.addEventListener("beforeunload", onBeforeUnload);
    document.addEventListener("click", onClick, true);
    return () => {
      window.removeEventListener("beforeunload", onBeforeUnload);
      document.removeEventListener("click", onClick, true);
    };
  }, [question]);
}

export default function SettingsPage() {
  const { settings, isLoading, updateSettings } = useSettings();
  const { toast, dismiss } = useToast();
  const [isSaving, setIsSaving] = useState(false);
  // A failure that belongs to no field; the others are shown as field errors
  const [saveError, setSaveError] = useState<string | null>(null);
  const [discardCount, setDiscardCount] = useState(0);
  const sentUpdate = useRef<Partial<Settings> | null>(null);
  // False once the user has left the page or undone the edits
  const isSaveBarShown = useRef(false);

  const form = useForm<SettingsFormValues>({
    resolver: zodResolver(settingsFormSchema, { errorMap: settingsErrorMap }),
    defaultValues: {} as SettingsFormValues,
    mode: "onChange",
  });

  const { dirtyFields, errors } = form.formState;
  const dirtyKeys = Object.keys(dirtyFields).filter(isSettingsKey);
  const hasChanges = dirtyKeys.length > 0;
  const errorTexts = Object.entries(errors).flatMap(([key, error]) => {
    const text = fieldErrorText(error);
    if (!text || !isSettingsKey(key)) return [];
    // The hub's own text already names the field
    return [error?.type === "hub" ? text : `${settingLabel(key)}: ${text}`];
  });

  useLeaveWarning(
    isSaving
      ? "Settings are still being saved, and leaving will not stop that. " +
          "Leave this page and discard any later changes?"
      : hasChanges
      ? "Leave this page and discard unsaved settings?"
      : null
  );

  useEffect(() => {
    isSaveBarShown.current = hasChanges;
    if (!hasChanges) {
      setSaveError(null); // It was about edits that are gone
    }
    return () => {
      isSaveBarShown.current = false;
    };
  }, [hasChanges]);

  // Runs on load and after each save
  useEffect(() => {
    if (!settings) return;

    const edits = pendingEdits(
      form.getValues(),
      dirtyKeys,
      sentUpdate.current
    );
    sentUpdate.current = null;

    form.reset(toFormValues(settings));
    for (const [key, value] of Object.entries(edits)) {
      form.setValue(key, value, { shouldDirty: true, shouldValidate: true });
    }
  }, [settings]);

  const save = async () => {
    if (!hasChanges || isSaving) return;

    setIsSaving(true);
    setSaveError(null);
    dismiss(); // "Settings saved" from an earlier save
    let update: Partial<Settings> = {};
    try {
      // Only the changed fields: an odd value already stored on the hub must not block a save
      if (!(await form.trigger(dirtyKeys))) return;

      update = collectUpdate(form.getValues(), dirtyKeys);
      const restarts = changesWifi(update);
      if (
        restarts &&
        !window.confirm(
          "Changing WiFi settings will restart the device. " +
            "If the new credentials are wrong, the device may become unreachable. Continue?"
        )
      ) {
        return;
      }

      sentUpdate.current = update;
      await updateSettings(update);
      toast({
        title: "Settings saved",
        description: restarts ? "The device is restarting." : undefined,
      });
    } catch (error) {
      sentUpdate.current = null;
      const text = saveErrorText(error);
      if (!isSaveBarShown.current) {
        toast({
          title: "Settings not saved",
          description: text,
          variant: "destructive",
        });
        return;
      }
      const field = saveErrorField(text, update);
      if (field) {
        form.setError(field, { type: "hub", message: text });
      } else {
        setSaveError(text);
      }
    } finally {
      setIsSaving(false);
    }
  };

  const discard = () => {
    if (settings) {
      form.reset(toFormValues(settings));
    }
    setSaveError(null);
    // The preset selectors read the form once, when they mount
    setDiscardCount(discardCount + 1);
  };

  return isLoading ? (
    <div className="flex justify-center h-screen space-x-4">
      <div className="w-1/5 h-full max-h-96">
        <Skeleton className="w-full h-full" />
      </div>
      <div className="w-3/5 h-full flex flex-col space-y-4">
        <Skeleton className="w-full h-10" />
        <Skeleton className="w-full h-10" />
        <Skeleton className="w-full h-10" />
      </div>
    </div>
  ) : (
    <FormProvider {...form}>
      <form
        onSubmit={(e) => {
          e.preventDefault();
          save();
        }}
      >
        <SidebarPillNav items={settingsNavItems}>
          <NetworkSettings navId="network" />
          <HardwareSettings navId="hardware" />
          <MQTTSettings key={`mqtt-${discardCount}`} navId="mqtt" />
          <RadioSettings navId="radio" />
          <StateSettings key={`state-${discardCount}`} navId="state" />
          <UDPSettings navId="udp" />
          <SystemSettings navId="system" />
        </SidebarPillNav>
        {hasChanges && (
          <div className="sticky bottom-0 z-10 mt-8 space-y-4 border-t bg-background py-4">
            {(saveError || errorTexts.length > 0) && (
              <Alert variant="destructive">
                <AlertTitle>Settings not saved</AlertTitle>
                <AlertDescription>
                  {saveError && <p>{saveError}</p>}
                  {errorTexts.map((text) => (
                    <p key={text}>{text}</p>
                  ))}
                </AlertDescription>
              </Alert>
            )}
            <div className="flex items-center space-x-2">
              <Button type="submit" disabled={isSaving}>
                {isSaving ? "Saving..." : "Save"}
              </Button>
              <Button variant="outline" onClick={discard} disabled={isSaving}>
                Discard
              </Button>
              <span className="text-sm text-muted-foreground">
                You have unsaved changes
              </span>
            </div>
          </div>
        )}
      </form>
    </FormProvider>
  );
}
