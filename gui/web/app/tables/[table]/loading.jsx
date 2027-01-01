// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what shows while a table is being read
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { useShell } from '../../../components/context.js';

export default function Loading() {
  const { t } = useShell();
  return <p className="wait" role="status">{t('Opening the table...')}</p>;
}
