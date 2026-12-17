export type LevelInput = string | Record<string, unknown>;

export type RgbaInput =
  | Uint8Array
  | Uint8ClampedArray
  | ArrayBuffer
  | ArrayBufferView
  | readonly number[];

export type SessionStatus = 'unloaded' | 'playing' | 'won' | 'lost';

export interface VerticalSliceSummary {
  ok: boolean;
  agents: number;
  ticks: number;
  rewindTick: number;
  arrived: number;
  rewoundArrived: number;
  replayedArrived: number;
  matches: boolean;
}

export interface SolveLevelResult {
  ok: boolean;
  solvable: boolean;
  par: number;
  totalCoins: number;
  reachableCoins: number;
  exitReachable: boolean;
  unreachableObjectives: number;
  error?: string;
}

export interface RepairLevelResult {
  ok: boolean;
  repaired: boolean;
  wasSolvable: boolean;
  nowSolvable: boolean;
  edits: number;
  par: number;
  levelJson: string;
  error?: string;
}

export interface DecodeShareResult {
  ok: boolean;
  code: string;
  levelJson: string;
}

export interface VerifyGhostReplayResult {
  ok: boolean;
  valid: boolean;
  won: boolean;
  steps: number;
  clearTime: number;
  status: SessionStatus | 'invalid';
  coinsCollected: number;
  totalCoins: number;
  levelCode: string;
  traceCode: string;
  stateDigest: string;
  error?: string;
}

export interface PhotoToLevelResult {
  ok: boolean;
  levelJson: string;
  solvable: boolean;
  par: number;
  walls: number;
  symbols: number;
  totalCoins: number;
  reachableCoins: number;
  exitReachable: boolean;
  error?: string;
}

export interface Vec3Json {
  x: number;
  y: number;
  z: number;
}

export interface EnemyPosJson {
  x: number;
  z: number;
}

export interface SessionState {
  loaded: boolean;
  status: SessionStatus;
  tick: number;
  player: Vec3Json;
  coinsCollected: number;
  totalCoins: number;
  coinsRemaining: number;
  hasExit: boolean;
  exit: Vec3Json;
  enemies: EnemyPosJson[];
  stateDigest: string;
}

export interface RawWasmDungeonSession {
  loadFromLevelJson(levelJson: string): boolean;
  step(moveX: number, moveZ: number, dt: number): boolean;
  stateJson(): string;
  stateDigest(): string;
  status(): SessionStatus;
  isLoaded(): boolean;
  delete(): void;
}

export interface ChartaWasmModule {
  verticalSliceSummary(): string;
  solveLevelJson(levelJson: string): string;
  repairLevelJson(levelJson: string): string;
  encodeShareCode(levelJson: string): string;
  decodeShareCode(share: string): string;
  verifyGhostReplay(levelJson: string, ghostShare: string): string;
  photoRgbaToLevel(rgbaBytes: Uint8Array | Uint8ClampedArray | readonly number[], width: number, height: number): string;
  WasmDungeonSession: new () => RawWasmDungeonSession;
}

export interface EmscriptenModuleOptions {
  locateFile?: (path: string, scriptDirectory: string) => string;
  wasmBinary?: ArrayBuffer | Uint8Array;
  print?: (text: string) => void;
  printErr?: (text: string) => void;
  [key: string]: unknown;
}

export type ChartaModuleFactory = (
  options?: EmscriptenModuleOptions
) => Promise<ChartaWasmModule>;

export interface LoadChartaOptions {
  moduleFactory?: ChartaModuleFactory;
  wasmModulePath?: string | URL;
  emscripten?: EmscriptenModuleOptions;
}

export declare class DungeonSession {
  constructor(rawSession: RawWasmDungeonSession);
  loadFromLevelJson(levelJson: LevelInput): boolean;
  step(moveX: number, moveZ: number, dt: number): boolean;
  stateJson(): string;
  state(): SessionState;
  stateDigest(): string;
  status(): SessionStatus;
  isLoaded(): boolean;
  dispose(): void;
}

export declare class ChartaRuntime {
  readonly raw: ChartaWasmModule;
  constructor(rawModule: ChartaWasmModule);
  verticalSliceSummary(): VerticalSliceSummary;
  solveLevelJson(levelJson: LevelInput): SolveLevelResult;
  repairLevelJson(levelJson: LevelInput): RepairLevelResult;
  encodeShareCode(levelJson: LevelInput): string;
  decodeShareCode(share: string): DecodeShareResult;
  verifyGhostReplay(levelJson: LevelInput, ghostShare: string): VerifyGhostReplayResult;
  photoRgbaToLevel(rgbaBytes: RgbaInput, width: number, height: number): PhotoToLevelResult;
  createSession(levelJson?: LevelInput): DungeonSession;
}

export declare function loadCharta(options?: LoadChartaOptions): Promise<ChartaRuntime>;
export default loadCharta;
