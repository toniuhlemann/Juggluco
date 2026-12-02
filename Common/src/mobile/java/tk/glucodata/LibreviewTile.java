/*      This file is part of Juggluco, an Android app to receive and display         */
/*      glucose values from Freestyle Libre 2 and 3 sensors.                         */
/*                                                                                   */
/*      Juggluco is free software: you can redistribute it and/or modify             */
/*      it under the terms of the GNU General Public License as published            */
/*      by the Free Software Foundation, either version 3 of the License, or         */
/*      (at your option) any later version.                                          */
/*                                                                                   */
/*      Juggluco is distributed in the hope that it will be useful, but              */
/*      WITHOUT ANY WARRANTY; without even the implied warranty of                   */
/*      MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.                         */
/*      See the GNU General Public License for more details.                         */

package tk.glucodata;

import android.os.Build;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

import androidx.annotation.RequiresApi;

/* Quick settings tile: pauses and resumes "send to LibreView" without going
   through the settings. Resuming skips the values of the pause, see
   Libreview.backlogDialog. */
@RequiresApi(api = Build.VERSION_CODES.N)
public class LibreviewTile extends TileService {
   private static boolean usable() {
      return Applic.initproccalled&&Libreview.configured(); //natives are loaded by Applic.onCreate
      }
   private void update() {
      final Tile tile=getQsTile();
      if(tile==null)
         return;
      final int state,subtitle;
      if(!usable()) {
         state=Tile.STATE_UNAVAILABLE;
         subtitle=R.string.tilelibreviewnotset;
         }
      else {
         if(Natives.getuselibreview()) {
            state=Tile.STATE_ACTIVE;
            subtitle=R.string.tilelibreviewsending;
            }
         else {
            state=Tile.STATE_INACTIVE;
            subtitle=R.string.tilelibreviewpaused;
            }
         }
      tile.setState(state);
      if(Build.VERSION.SDK_INT>=Build.VERSION_CODES.Q)
         tile.setSubtitle(getString(subtitle));
      tile.updateTile();
      }
   @Override
   public void onStartListening() {
      update();
      }
   /* Pausing needs no unlock: it only holds values back, and a tap on the
      locked screen that waited for an unlock never paused (01.12.2026).
      Resuming asks first, so it unlocks. */
   @Override
   public void onClick() {
      if(usable()&&Natives.getuselibreview()) {
         pause();
         return;
         }
      if(isLocked())
         unlockAndRun(this::toggle);
      else
         toggle();
      }
   private void pause() {
      Libreview.setpaused(this,true);
      Natives.setuselibreview(false);
      update();
      }
   private void toggle() {
      if(!usable()) {
         update();
         return;
         }
      if(Natives.getuselibreview()) {
         pause();
         return;
         }
      final Runnable enable=()-> {
         Libreview.setpaused(this,false);
         Natives.setuselibreview(true);
         update();
         };
      final var backlog=Libreview.backlogDialog(this,enable);
      if(backlog!=null)
         showDialog(backlog);
      else
         enable.run();
      }
   }
