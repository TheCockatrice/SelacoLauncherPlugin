# SelacoLauncherPlugin
Launcher used in Selaco for managing Stats, Achievements and Workshop items.  While this was made specifically for Selaco, this plugin can work for any GZDoom/UZDoom powered game with minor modifications. 

See https://github.com/TheCockatrice/GZSelaco for the engine side changes.


# Build Instructions
- First, download the latest Steamworks SDK:
    https://partner.steamgames.com/downloads/steamworks_sdk.zip

- Unzip the contents and copy the /sdk/public/steam directory into 'steam' directory in this project.

- Build with CMAKE or the included SteamDownloader.sln in Visual Studio

- The executable must be placed in the same directory as your engine executable (Selaco, GZDoom, UZDoom etc).  If you want to run the launcher directly (not through Steam) you will need to create a `steamappid.txt` file in the same folder that contains only the Steam APP ID that you are working with.