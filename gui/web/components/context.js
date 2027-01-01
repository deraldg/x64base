// @dottalk.file v1
// subsystem: gui
// layer: gui
// owns: what the frame around a page gives to every part of it
// project: project.x64base.gui
// lane: AIF-201
// owner: member.derald
// status: experimental
'use client';
import { createContext, useContext } from 'react';

export const Context = createContext(null);
/** { base, t(english, values), count(n), setRow(cells | null), setPlace(text), setTarget, openForm, version, last }: where the
 *  app's addresses start (lib/apps.js), the words of the reader's language (lib/words.js), a count of rows as the region writes it, and how a page tells the frame what is selected.
 *  setTarget({ table, id, preset } | null) says which row the buttons mean, and
 *  openForm('save' | 'add' | 'delete') is those buttons. After a change `version` is another
 *  number, so lists are read again, and `last` is { table, id }, the row it was. */
export const useShell = () => useContext(Context);
